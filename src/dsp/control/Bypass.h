#pragma once

#include "dsp/control/Smoother.h"
#include "dsp/delay/BlockDelay.h"

namespace spritz::dsp
{
/** Keeps a copy of a device's input, delayed by the device's latency, and crossfades to it
    over 10 ms when the device is bypassed. The copy also serves as the dry side of a mix. */
class Bypass
{
public:
    void prepare (double sampleRate, int maxBlockSize, int latency)
    {
        fade.prepare (sampleRate, 0.01);
        input.prepare (latency, maxBlockSize);
    }

    void reset()
    {
        fade.snap (fade.targetValue());
        input.reset();
    }

    void setBypassed (bool shouldBypass)        { fade.setTarget (shouldBypass ? 1.0f : 0.0f); }

    /** Call before processing, with at most maxBlockSize samples. */
    void capture (const float* left, const float* right, int numSamples)    { input.push (left, right, numSamples); }

    /** The captured block, delayed by the latency. */
    const float* dry (std::size_t channel) const        { return input.delayed (channel); }

    /** Call after processing. When fully bypassed the output is an exact copy of the input. */
    void apply (float* left, float* right, int numSamples)
    {
        if (! fade.isMoving() && fade.targetValue() == 0.0f)
            return;

        for (int n = 0; n < numSamples; ++n)
        {
            const float amount = fade.next();
            left[n] = amount == 1.0f ? dry (0)[n] : left[n] + amount * (dry (0)[n] - left[n]);
            right[n] = amount == 1.0f ? dry (1)[n] : right[n] + amount * (dry (1)[n] - right[n]);
        }
    }

private:
    BlockDelay input;
    LinearSmoother fade;
};
}
