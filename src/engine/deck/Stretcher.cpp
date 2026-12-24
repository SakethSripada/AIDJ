#include "engine/deck/Stretcher.h"
#include "engine/deck/TapeReader.h"
#include <cmath>
#include <random>
#include <signalsmith-stretch/signalsmith-stretch.h>

namespace aidj::engine
{
struct Stretcher::Impl
{
    // The default engine differs between standard libraries, and the default seed between runs.
    signalsmith::stretch::SignalsmithStretch<float, std::minstd_rand> stretch;
    float highestTone;                                  // above it, noise keeps its place when the pitch is shifted

    Impl (int channels, double sampleRate, std::uint32_t seed)
        : stretch ((long) (seed & 0x7fffffffu)), highestTone ((float) (8000.0 / sampleRate))
    {
        // Split computation spreads the work of a hop evenly over the blocks.
        stretch.presetDefault (channels, (float) sampleRate, true);
    }
};

Stretcher::Stretcher (int channels, double sampleRate, std::uint32_t seed)
    : impl (std::make_unique<Impl> (channels, sampleRate, seed)), numChannels (channels)
{
}

Stretcher::~Stretcher() = default;

int Stretcher::inputLatency() const                     { return impl->stretch.inputLatency(); }
int Stretcher::outputLatency() const                    { return impl->stretch.outputLatency(); }
int Stretcher::historyLength() const                    { return impl->stretch.seekLength(); }

void Stretcher::begin (const float* const* history, int frames, double rate) noexcept
{
    impl->stretch.reset();
    impl->stretch.seek (history, frames, rate);
}

void Stretcher::setSemitones (float wanted) noexcept
{
    if (wanted == semitones) return;
    semitones = wanted;
    impl->stretch.setTransposeSemitones (wanted, impl->highestTone);
}

void Stretcher::process (const float* const* input, int numInput, float* const* output, int numOutput) noexcept
{
    impl->stretch.process (input, numInput, output, numOutput);
}

StretcherPool::StretcherPool (int count, double sampleRate, std::uint32_t seed)
{
    for (int i = 0; i < count * 2; ++i)
        all.push_back (std::make_unique<Stretcher> (i % 2 == 0 ? 2 : maxChannels, sampleRate, seed + (std::uint32_t) i));

    for (const auto& s : all) available.push_back (s.get());
}

Stretcher* StretcherPool::borrow (int channels) noexcept
{
    for (std::size_t i = available.size(); i-- > 0;)
    {
        if (available[i]->channels() != channels) continue;
        auto* const lent = available[i];
        available.erase (available.begin() + (std::ptrdiff_t) i);
        return lent;
    }

    return nullptr;
}

void StretcherPool::giveBack (Stretcher* s) noexcept
{
    // There is room: only what was borrowed comes back.
    if (s != nullptr) available.push_back (s);
}
}
