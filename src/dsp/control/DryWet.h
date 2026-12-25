#pragma once

#include "dsp/control/Smoother.h"

namespace spritz::dsp
{
/** The mix and output level of an effect with no latency. */
class DryWet
{
public:
    void prepare (double sampleRate)
    {
        mix.prepare (sampleRate, 0.02);
        gain.prepare (sampleRate, 0.02);
    }

    void reset()
    {
        mix.snap (mix.targetValue());
        gain.snap (gain.targetValue());
    }

    void setMixPercent (float percent)      { mix.setTarget (percent * 0.01f); }
    void setOutputDb (float db)             { gain.setTarget (dbToGain (db)); }

    /** Replaces the wet pair with the finished output. */
    void process (float dryLeft, float dryRight, float& left, float& right)
    {
        const float m = mix.next(), g = gain.next();
        const float wetGain = m * g, dryGain = (1.0f - m) * g;
        left = dryLeft * dryGain + left * wetGain;
        right = dryRight * dryGain + right * wetGain;
    }

private:
    LinearSmoother mix, gain;
};
}
