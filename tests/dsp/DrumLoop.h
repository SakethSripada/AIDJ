#pragma once

#include "dsp/core/Math.h"
#include "dsp/core/Random.h"
#include "dsp/sample/SampleBuffer.h"

namespace spritz::dsp::test
{
/** A synthesized drum loop whose hits are known to the sample. */
struct DrumLoop
{
    std::vector<float> audio;
    std::vector<std::int64_t> hits;
    double sampleRate = 44100, beatsPerMinute = 120;

    std::shared_ptr<const SampleBuffer> buffer() const      { return SampleBuffer::create (audio, {}, sampleRate); }

    static DrumLoop make (unsigned seed, int bars = 2)
    {
        Random random (seed);
        DrumLoop loop;
        loop.sampleRate = seed % 2 == 0 ? 44100 : 48000;
        loop.beatsPerMinute = 75.0 + 95.0 * random.unipolar();
        const double step = 15.0 / loop.beatsPerMinute * loop.sampleRate;
        loop.audio.resize ((std::size_t) std::llround (step * 16 * bars));

        for (int i = 0; i < 16 * bars; ++i)
        {
            const int beat = i % 8;
            const bool kick = beat == 0 || random.unipolar() < 0.12f;
            const bool snare = beat == 4;
            const bool hat = i % 2 == 0 || random.unipolar() < 0.3f;

            if (! kick && ! snare && ! hat)
                continue;

            const double jitter = i == 0 ? 0.0 : random.bipolar() * 0.004 * loop.sampleRate;
            const auto start = (std::int64_t) std::llround (i * step + jitter);
            loop.hits.push_back (start);

            if (kick)   loop.add (start, random, 0.8f, 0.25, 0);
            if (snare)  loop.add (start, random, 0.7f, 0.15, 1);
            if (hat)    loop.add (start, random, 0.15f + 0.2f * random.unipolar(), 0.03 + 0.03 * random.unipolar(), 2);
        }

        // Room noise 60 dB down.
        for (auto& x : loop.audio)
            x += 0.001f * random.bipolar();

        return loop;
    }

private:
    void add (std::int64_t start, Random& random, float level, double decaySeconds, int kind)
    {
        double phase = 0, previous = 0;

        for (std::int64_t i = 0; start + i < (std::int64_t) audio.size() && (double) i < 6.0 * decaySeconds * sampleRate; ++i)
        {
            const double t = (double) i / sampleRate, envelope = std::exp (-t / decaySeconds) * std::min (1.0, t * 4000.0 + 0.1);
            const double noise = random.bipolar(), bright = noise - previous;
            previous = noise;
            phase += (kind == 0 ? 50.0 + 200.0 * std::exp (-t / 0.02) : 190.0) / sampleRate;
            const double tone = std::sin (twoPi * phase);
            const double x = kind == 0 ? tone : kind == 1 ? 0.5 * tone + 0.6 * noise : 0.7 * bright;
            audio[(std::size_t) (start + i)] += (float) (level * envelope * x);
        }
    }
};
}
