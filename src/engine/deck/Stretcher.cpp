#include "engine/deck/Stretcher.h"
#include "engine/CompiledPlan.h"
#include "engine/deck/SincReader.h"
#include <algorithm>
#include <bungee/Bungee.h>
#include <cmath>

namespace spritz::engine
{
namespace
{
/** A grain is a window of sound eight hops long, and the output overlaps four of them. */
constexpr int hopsPerGrain = 8, hopsPerWindow = 4;

/** A tempo that is the original one up to rounding should count as that. */
double withoutDust (double position)                    { return std::round (position * 1024) / 1024; }
}

/** Grains lie on a grid of sound that is stretched but not yet transposed. A higher pitch is that sound read
    faster, and stretched by so much more. */
struct Stretcher::Impl
{
    Impl (int channels, double sampleRate)
        : bungee ({ (int) std::lround (sampleRate), (int) std::lround (sampleRate) }, channels),
          hop (bungee.maxInputFrameCount() / 4 / hopsPerGrain), size (hop + sinc::longest * 4 + 1024),
          storage ((std::size_t) (size * channels))
    {
        for (std::size_t c = 0; c < (std::size_t) channels; ++c) sound[c] = storage.data() + c * (std::size_t) size;
    }

    void makeGrain (double tape, double rate, const Course&, const PcmAsset&, TapeReader&, const Workspace&, int channels) noexcept;
    void append (const Bungee::OutputChunk&, int channels) noexcept;

    Bungee::Stretcher<Bungee::Basic> bungee;
    int hop, size;
    std::vector<float> storage;
    ChannelPointers sound {};

    double here = 0;                                    // in the stretched sound, where the next quantum starts
    Frame nextGrain = 0;
    Frame soundStart = 0, soundEnd = 0;                 // what `sound` holds
    Frame wholeFrom = 0;
    Frame fed = 0;
    bool hasBegun = false, isWhole = false;
};

Stretcher::Stretcher (int channels, double sampleRate)
    : impl (std::make_unique<Impl> (channels, sampleRate)), numChannels (channels)
{
}

Stretcher::~Stretcher() = default;

Frame Stretcher::warmUp() const                         { return 2 * impl->hop; }
int Stretcher::controlDelay() const                     { return hopsPerWindow / 2 * impl->hop; }
int Stretcher::readAhead() const                        { return controlDelay() + hopsPerGrain / 2 * impl->hop; }
int Stretcher::longestRead() const                      { return hopsPerGrain * impl->hop; }
bool Stretcher::isWhole() const                         { return impl->isWhole; }
Frame Stretcher::readUpTo() const                       { return impl->fed; }

void Stretcher::begin (Frame time, int stagger) noexcept
{
    auto& s = *impl;
    s.here = (double) time;
    s.nextGrain = (Frame) std::floor ((s.here - stagger) / s.hop) * s.hop + stagger;
    s.wholeFrom = s.nextGrain + s.hop;
    s.soundStart = s.soundEnd = s.nextGrain - 2 * s.hop;
    s.hasBegun = s.isWhole = false;
}

void Stretcher::Impl::makeGrain (double tape, double rate, const Course& course, const PcmAsset& asset, TapeReader& reader, const Workspace& work, int channels) noexcept
{
    Bungee::Request request { withoutDust (tape), rate, 1.0, ! hasBegun, resampleMode_autoOut };
    hasBegun = true;

    // Told relative to the grain, since they are counted in less than 64 bits.
    const auto center = (Frame) std::llround (request.position);
    const auto chunk = bungee.specifyGrain (request, (double) center);
    const int length = chunk.end - chunk.begin;
    reader.read (course, asset, center + chunk.begin, length, work.channels());
    bungee.analyseGrain (work.channels()[0], work.channels()[1] - work.channels()[0]);
    fed = center + chunk.end;

    Bungee::OutputChunk made {};
    bungee.synthesiseGrain (made);
    append (made, channels);
    nextGrain += hop;
}

void Stretcher::Impl::append (const Bungee::OutputChunk& made, int channels) noexcept
{
    const auto held = (int) (soundEnd - soundStart);
    const int drop = std::max (0, held + made.frameCount - size);

    for (std::size_t c = 0; c < (std::size_t) channels; ++c)
    {
        std::copy (sound[c] + drop, sound[c] + held, sound[c]);
        std::copy_n (made.data + (std::ptrdiff_t) c * made.channelStride, made.frameCount, sound[c] + held - drop);
    }

    soundStart += drop;
    soundEnd += made.frameCount;
}

int Stretcher::process (const Course& course, double ahead, float semitones, const PcmAsset& asset, TapeReader& reader,
                        const Workspace& work, const ChannelPointers& out) noexcept
{
    auto& s = *impl;
    const double pitch = std::exp2 ((double) semitones / 12);
    const int bank = sinc::bankFor (pitch), reach = sinc::reachOf (bank);
    int made = 0;

    // One at a time also at the start, when several are missing: nobody listens yet.
    if (s.soundEnd < (Frame) std::ceil (s.here + quantum * pitch) + reach)
    {
        const double heardIn = ahead + ((double) s.nextGrain - s.here) / pitch, before = heardIn - s.hop / pitch;
        const double tape = course.tapeAt (heardIn);
        s.makeGrain (tape, (tape - course.tapeAt (before)) / s.hop, course, asset, reader, work, numChannels);
        made = 1;
    }

    std::array<double, quantum> positions;
    for (std::size_t i = 0; i < positions.size(); ++i) positions[i] = s.here + (double) i * pitch;

    const auto first = (Frame) std::floor (s.here) - reach + 1;
    const bool isThere = first >= s.soundStart && s.soundEnd >= (Frame) std::ceil (s.here + quantum * pitch) + reach;
    s.isWhole = isThere && first >= s.wholeFrom;

    if (! isThere)
        for (std::size_t c = 0; c < (std::size_t) numChannels; ++c) std::fill_n (out[c], quantum, 0.0f);
    else if (pitch == 1 && s.here == std::floor (s.here))
        for (std::size_t c = 0; c < (std::size_t) numChannels; ++c) std::copy_n (s.sound[c] + ((Frame) s.here - s.soundStart), quantum, out[c]);
    else
        sinc::read (bank, positions, s.soundStart, s.sound, numChannels, out);

    s.here += quantum * pitch;
    return made;
}
}
