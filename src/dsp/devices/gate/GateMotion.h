#pragma once

#include "dsp/core/FastMath.h"
#include "dsp/core/Math.h"

namespace spritz::dsp
{
/** The gain of a gate that is told when to open and shut. Opening follows half a cosine over
    exactly the attack time, so that a short attack can be over before the hit that caused it.
    Shutting falls evenly to the ear, by 63% of the way in the release time. */
class GateMotion
{
public:
    void prepare (double rate)              { sampleRate = rate; }

    void setTimes (double attackSeconds, double releaseSeconds)
    {
        step = 1.0f / (float) std::max (1.0, attackSeconds * sampleRate);
        release = (float) onePoleCoefficient (releaseSeconds, sampleRate);
    }

    /** Settles at once. */
    void snap (float db)                    { gainDb = db; position = 1; isOpen = false; destination = db; }

    /** Moves toward a gain in dB and returns the present one. */
    float next (bool shouldBeOpen, float targetDb)
    {
        if (shouldBeOpen != isOpen || (shouldBeOpen && targetDb != destination))
        {
            isOpen = shouldBeOpen;
            destination = targetDb;
            startGain = fastDbToGain (gainDb);
            endGain = fastDbToGain (targetDb);
            position = 0;
        }

        if (! isOpen)
        {
            gainDb += release * (targetDb - gainDb);
        }
        else if (position < 1.0f)
        {
            position = std::min (1.0f, position + step);
            const float risen = 0.5f - 0.5f * std::cos ((float) pi * position);
            gainDb = position == 1.0f ? targetDb : fastGainToDb (startGain + risen * (endGain - startGain));
        }

        return gainDb;
    }

private:
    double sampleRate = 48000;
    float gainDb = 0, destination = 0, startGain = 1, endGain = 1, position = 1, step = 1, release = 1;
    bool isOpen = false;
};
}
