#pragma once

#include "dsp/control/Smoother.h"

namespace spritz::dsp
{
/** Turns an effect's wet signal down while the dry signal plays, and lets it back up in the
    gaps. The reduction reaches its full depth for material peaking above about -18 dBFS. */
class Ducker
{
public:
    void prepare (double rate)
    {
        sampleRate = rate;
        attack = (float) onePoleCoefficient (0.005, rate);
        peakDecay = (float) std::exp (-1.0 / (0.03 * rate));
        depth.prepare (rate, 0.02);
        setReleaseMilliseconds (releaseMs);
        reset();
    }

    void reset()                                    { peak = reductionDb = 0; depth.snap (depth.targetValue()); }
    void setDepthDb (float db)                      { depth.setTarget (db); }

    void setReleaseMilliseconds (float ms)
    {
        releaseMs = ms;
        release = (float) onePoleCoefficient (ms * 0.001, sampleRate);
    }

    /** Returns the gain for the wet signal. */
    float next (float dryLeft, float dryRight)
    {
        const float maximum = depth.next();
        peak = std::max ({ std::abs (dryLeft), std::abs (dryRight), peak * peakDecay });

        if (maximum == 0.0f && reductionDb < 1.0e-3f)
            return 1.0f;

        const float level = std::clamp ((gainToDb (peak) + 48.0f) / 30.0f, 0.0f, 1.0f);
        const float wanted = maximum * level * level * (3.0f - 2.0f * level);
        reductionDb += (wanted - reductionDb) * (wanted > reductionDb ? attack : release);
        return dbToGain (-reductionDb);
    }

private:
    double sampleRate = 48000;
    LinearSmoother depth;
    float attack = 1, release = 1, releaseMs = 200, peakDecay = 0, peak = 0, reductionDb = 0;
};
}
