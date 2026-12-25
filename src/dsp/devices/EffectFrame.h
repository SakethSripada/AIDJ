#pragma once

#include "dsp/control/Bypass.h"
#include "dsp/control/Meter.h"
#include "dsp/core/AudioTap.h"
#include "dsp/core/Denormals.h"
#include "dsp/Processor.h"

namespace spritz::dsp
{
/** What stands around the signal path of an effect: clean input, meters, mix, output level and
    bypass. It hands the audio on in short chunks, so that devices can keep ramps on the stack. */
class EffectFrame
{
public:
    static constexpr int maxChunk = 64;

    struct Ramp
    {
        alignas (16) std::array<float, maxChunk> values;

        float operator[] (int n) const  { return values[(std::size_t) n]; }
        float& operator[] (int n)       { return values[(std::size_t) n]; }
        float* data()                   { return values.data(); }
    };

    struct Chunk
    {
        std::array<float*, 2> audio;                // the input, to be replaced with the processed sound
        std::array<const float*, 2> dry;            // the input, as late as the processed sound has to be
        std::array<const float*, 2> sidechain;      // null when nothing is routed
        int start = 0, numSamples = 0;              // within the block
    };

    /** Allocates. */
    void prepare (double sampleRate, int latency)
    {
        mix.prepare (sampleRate, 0.02);
        output.prepare (sampleRate, 0.02);
        bypass.prepare (sampleRate, maxChunk, latency);
        inputPeak.prepare (sampleRate);
        outputPeak.prepare (sampleRate);
        waves.prepare (16384);
    }

    void reset()
    {
        mix.snap (mix.targetValue());
        output.snap (output.targetValue());
        bypass.reset();
        inputPeak.reset();
        outputPeak.reset();
    }

    /** A device that blends in its own way leaves the mix at 100. */
    void setParameters (float mixPercent, float outputDb, bool isBypassed)
    {
        mix.setTarget (mixPercent * 0.01f);
        output.setTarget (dbToGain (outputDb));
        bypass.setBypassed (isBypassed);
    }

    template <typename Process>
    void process (Block& block, Process&& processChunk)
    {
        const ScopedNoDenormals noDenormals;

        for (int start = 0; start < block.numSamples; start += maxChunk)
        {
            const int count = std::min (maxChunk, block.numSamples - start);
            Chunk chunk { { block.left + start, block.right + start }, {}, {}, start, count };
            const float* keys[] { block.sidechainLeft, block.sidechainRight };
            Ramp usableKeys[2];

            for (std::size_t c = 0; c < 2; ++c)
            {
                clean (chunk.audio[c], chunk.audio[c], count);

                if (keys[0] != nullptr && keys[1] != nullptr)
                {
                    clean (keys[c] + start, usableKeys[c].data(), count);
                    chunk.sidechain[c] = usableKeys[c].data();
                }
            }

            inputPeak.update (peakOf (chunk), count);
            bypass.capture (chunk.audio[0], chunk.audio[1], count);
            chunk.dry = { bypass.dry (0), bypass.dry (1) };
            processChunk (chunk);

            for (int n = 0; n < count; ++n)
            {
                const float wet = mix.next(), gain = output.next();

                for (std::size_t c = 0; c < 2; ++c)
                    chunk.audio[c][n] = gain * (chunk.dry[c][n] + wet * (chunk.audio[c][n] - chunk.dry[c][n]));
            }

            outputPeak.update (peakOf (chunk), count);
            bypass.apply (chunk.audio[0], chunk.audio[1], count);
            showWaves (chunk);
        }
    }

    float inputDb() const               { return gainToDb (inputPeak.value()); }
    float outputDb() const              { return gainToDb (outputPeak.value()); }

    /** For a drawing of the sound before and after: frames of the input in time with the output,
        and the output, each as the mean of both channels. */
    AudioTap& waveTap()                 { return waves; }

private:
    static void clean (const float* from, float* to, int numSamples)
    {
        for (int n = 0; n < numSamples; ++n)
            to[n] = isUsable (from[n]) ? from[n] : 0.0f;
    }

    static float peakOf (const Chunk& chunk)
    {
        float peak = 0;

        for (int n = 0; n < chunk.numSamples; ++n)
            peak = std::max (peak, std::max (std::abs (chunk.audio[0][n]), std::abs (chunk.audio[1][n])));

        return peak;
    }

    void showWaves (const Chunk& chunk)
    {
        if (! waves.isActive())
            return;

        std::array<AudioTap::Frame, maxChunk> frames;

        for (int n = 0; n < chunk.numSamples; ++n)
            frames[(std::size_t) n] = { 0.5f * (chunk.dry[0][n] + chunk.dry[1][n]), 0.5f * (chunk.audio[0][n] + chunk.audio[1][n]) };

        waves.write (std::span (frames).first ((std::size_t) chunk.numSamples));
    }

    LinearSmoother mix, output;
    Bypass bypass;
    PeakMeter inputPeak, outputPeak;
    AudioTap waves;
};

/** A device whose sound can be drawn before and after, see EffectFrame::waveTap(). */
class HasWaves
{
public:
    virtual ~HasWaves() = default;
    virtual AudioTap& waveTap() = 0;
};
}
