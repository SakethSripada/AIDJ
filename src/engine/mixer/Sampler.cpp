#include "engine/mixer/Sampler.h"
#include "dsp/delay/FixedSincTable.h"

namespace spritz::engine::mix
{
namespace
{
using Kernel = dsp::FixedSincTable<16>;
constexpr int reach = 8;                        // samples that the kernel needs on both sides
constexpr double fastest = 4;                   // of a sound in sync, against its own speed
constexpr int endFade = 96;                     // where a sound is cut off, so that it doesn't click
}

void Sampler::prepare (double newSampleRate)
{
    sampleRate = newSampleRate;
    (void) Kernel::shared();
    reset();
}

void Sampler::reset()
{
    for (auto& v : voices) v = {};
}

void Sampler::play (int slot, const PcmAsset& asset, float gain, bool loops, double lengthBeats, bool inSync, Frame offset, Frame length, int delay)
{
    auto& v = voices[(std::size_t) slot];
    leave (v);
    v.asset = &asset;
    v.offset = offset;
    v.length = std::min (length > 0 ? length : asset.frames(), asset.frames() - offset);
    v.gain = gain;
    v.loops = loops;
    v.position = -delay;
    v.lengthBeats = inSync ? std::max (0.0, lengthBeats) : 0.0;
    v.isWaiting = v.lengthBeats > 0;

    if (v.length <= 0) v.asset = nullptr;
}

void Sampler::stop (int slot)
{
    auto& v = voices[(std::size_t) slot];
    leave (v);
    v.asset = nullptr;
}

/** Keeps the next few milliseconds, faded out, so that a stop or a new start is no click. */
void Sampler::leave (Voice& v)
{
    if (v.asset == nullptr || v.isWaiting)
        return;

    MixerTime time { 0, lastBeat, 1.0 / framesPerBeat };
    auto rest = v;

    for (int start = 0; start < fadeFrames; start += quantum, time.beat += quantum * time.beatsPerFrame)
        if (! render (rest, time, v.leaving[0].data() + start, v.leaving[1].data() + start))
            for (auto& channel : v.leaving)
                std::fill (channel.begin() + start + quantum, channel.end(), 0.0f);

    for (auto& channel : v.leaving)
        for (int n = 0; n < fadeFrames; ++n)
            channel[(std::size_t) n] *= 1.0f - (float) (n + 1) / (float) fadeFrames;

    v.leavingPosition = 0;
}

void Sampler::read (const Voice& v, Frame from, int count, float* left, float* right) const
{
    std::fill_n (left, count, 0.0f);
    std::fill_n (right, count, 0.0f);

    for (int done = 0; done < count;)
    {
        const Frame place = from + done;

        if (place < 0)
        {
            done += (int) std::min<Frame> (count - done, -place);
            continue;
        }

        const Frame within = v.loops ? place % v.length : place;
        if (within >= v.length) return;

        const int run = (int) std::min<Frame> ({ count - done, v.length - within, quantum });
        std::array<float, quantum> l, r;

        for (int stem = 0; stem < v.asset->stems(); ++stem)
        {
            v.asset->read (stem, v.offset + within, std::span (l).first ((std::size_t) run), std::span (r).first ((std::size_t) run));

            for (int n = 0; n < run; ++n)
            {
                const float fade = std::min (1.0f, (float) (v.length - within - n) / (float) endFade);
                left[done + n] += fade * l[(std::size_t) n];
                right[done + n] += fade * r[(std::size_t) n];
            }
        }

        done += run;
    }
}

/** One quantum of a voice. Returns false when it has come to its end. */
bool Sampler::render (Voice& v, const MixerTime& time, float* left, float* right) const
{
    if (v.lengthBeats == 0)
    {
        read (v, v.position, quantum, left, right);
        v.position += quantum;
    }
    else
    {
        if (v.isWaiting)
        {
            // Starts now if a beat has only just gone by, as when it was asked for exactly on one.
            constexpr double late = 0.02;
            v.startBeat = std::ceil (time.beat - (double) v.position * time.beatsPerFrame - late);
            v.isWaiting = false;
        }

        // The place follows from the beat, so it can't drift.
        const double perBeat = (double) v.length / v.lengthBeats, start = (time.beat - v.startBeat) * perBeat;
        const double speed = std::min (fastest, time.beatsPerFrame * perBeat);
        const auto first = (Frame) std::floor (start) - reach;
        constexpr int most = (int) fastest * quantum + 2 * reach + 2;
        std::array<float, most> l, r;
        read (v, first, std::min (most, (int) std::ceil (speed * quantum) + 2 * reach + 2), l.data(), r.data());

        const auto& kernel = Kernel::shared();
        const int cutoff = kernel.cutoffFor (speed);

        for (int n = 0; n < quantum; ++n)
        {
            const double place = start + n * speed - (double) first;
            const int whole = (int) place;
            const auto y = kernel.read (l.data() + whole, r.data() + whole, place - whole, cutoff);
            left[n] = y[0];
            right[n] = y[1];
        }

        v.position = (Frame) (start + quantum * speed);
    }

    for (int n = 0; n < quantum; ++n)
    {
        left[n] *= v.gain;
        right[n] *= v.gain;
    }

    return v.loops || v.position < v.length;
}

bool Sampler::process (StereoBlock& mix, const MixerTime& time)
{
    bool isAnything = false;

    for (auto& v : voices)
    {
        if (v.asset != nullptr)
        {
            StereoBlock sound;
            if (! render (v, time, sound.channels[0].data(), sound.channels[1].data())) v.asset = nullptr;
            add (mix, sound);
            isAnything = true;
        }

        if (v.leavingPosition < fadeFrames)
        {
            for (std::size_t c = 0; c < 2; ++c)
                for (std::size_t n = 0; n < (std::size_t) quantum; ++n)
                    mix.channels[c][n] += v.leaving[c][(std::size_t) v.leavingPosition + n];

            v.leavingPosition += quantum;
            isAnything = true;
        }
    }

    lastBeat = time.beat + quantum * time.beatsPerFrame;
    framesPerBeat = 1.0 / time.beatsPerFrame;
    return isAnything;
}
}
