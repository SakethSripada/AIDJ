#pragma once

#include "dsp/core/Double2.h"
#include "dsp/core/Math.h"

namespace spritz::dsp
{
/** Takes away a constant offset, such as an uneven saturation curve or a filtered saturator
    leaves behind, and nothing else that can be heard: a first-order high-pass at 5 Hz.
    Sample is float, double or Double2. */
template <typename Sample = double>
class DcBlocker
{
public:
    void prepare (double sampleRate, double hz = 5.0)
    {
        const double g = std::tan (pi * hz / sampleRate);
        coefficient = g / (1.0 + g);
        reset();
    }

    void reset()                { state = {}; }

    Sample process (Sample x)
    {
        const Sample step = (x - state) * Sample (coefficient), offset = state + step;
        state = offset + step;
        return x - offset;
    }

private:
    Sample state {};
    double coefficient = 0;
};

/** The same for a synth's voices: single precision, left and right together, and with a corner so
    low that the level and phase of a deep bass stay as they are. */
class VoiceDcBlocker
{
public:
    void prepare (double sampleRate)
    {
        constexpr double hz = 2.0;
        share = 1.0 - std::exp (-twoPi * hz / sampleRate);
        reset();
    }

    void reset()                { offset = 0.0; }

    void process (float* left, float* right, int numSamples)
    {
        const Double2 take = share, keep = 1.0 - share;
        auto o = offset;

        for (int i = 0; i < numSamples; ++i)
        {
            const Double2 in ((double) left[i], (double) right[i]);
            const auto out = in - o;
            o = o * keep + in * take;
            left[i] = (float) out.first();
            right[i] = (float) out.second();
        }

        // Never lets the tail reach numbers that are slow to compute.
        offset = Double2 (std::abs (o.first()) < 1.0e-12 ? 0.0 : o.first(), std::abs (o.second()) < 1.0e-12 ? 0.0 : o.second());
    }

private:
    Double2 offset {};
    double share = 0;
};
}
