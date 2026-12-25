#pragma once

#include "dsp/core/Math.h"

namespace spritz::dsp
{
/** Moves a delay time to a new value in one of two ways: by gliding, which bends the pitch
    like a tape machine, or by fading between two read positions, which doesn't. */
class DelayTime
{
public:
    enum class Change { glide, crossfade };

    /** Where to read. `next` only counts while its gain is above zero. */
    struct Taps
    {
        double current = 0, next = 0;       // samples
        float currentGain = 1, nextGain = 0;
        double speed = 1;                   // of the read position, for choosing a kernel
    };

    void prepare (double rate, double crossfadeSeconds)
    {
        sampleRate = rate;
        fadeLength = std::max (1, (int) std::lround (rate * crossfadeSeconds));
        coincident = rate * 0.001;
        snap (target);
    }

    void setGlideSeconds (double seconds)
    {
        // Two one-pole stages in a row are 99% settled after about 6.6 time constants.
        glideCoefficient = onePoleCoefficient (seconds / 6.6, sampleRate);
    }

    void setChange (Change newChange)       { change = newChange; }

    void snap (double samples)
    {
        target = current = leader = samples;
        fadePosition = 0;
        fading = false;
    }

    /** Whole numbers keep a feedback loop free of interpolation once the time has settled. */
    void setTarget (double samples)         { target = samples; }

    double targetSamples() const            { return target; }

    Taps next()
    {
        if (! fading && current == target)
            return { current, current, 1.0f, 0.0f, 1.0 };

        if (fading || change == Change::crossfade)
            return crossfade();

        leader += (target - leader) * glideCoefficient;
        const double previous = current;
        current += (leader - current) * glideCoefficient;

        if (std::abs (target - current) < 1.0e-3 && std::abs (target - leader) < 1.0e-3)
            current = leader = target;

        return { current, current, 1.0f, 0.0f, 1.0 - (current - previous) };
    }

private:
    Taps crossfade()
    {
        if (! fading)
        {
            fading = true;
            fadeTarget = target;
            fadePosition = 0;

            // Two copies a fraction of a millisecond apart add in phase, so they need gains
            // that sum to one. Further apart, their powers add.
            inPhase = std::abs (fadeTarget - current) < coincident;
        }

        ++fadePosition;
        const float t = (float) fadePosition / (float) fadeLength;
        Taps taps { current, fadeTarget, 1.0f - t, t, 1.0 };

        if (! inPhase)
        {
            taps.currentGain = std::cos (t * (float) (pi * 0.5));
            taps.nextGain = std::sin (t * (float) (pi * 0.5));
        }

        if (fadePosition >= fadeLength)
        {
            current = leader = fadeTarget;
            fading = false;
            return { current, current, 1.0f, 0.0f, 1.0 };
        }

        return taps;
    }

    double sampleRate = 48000, coincident = 48, glideCoefficient = 1;
    double target = 0, current = 0, leader = 0, fadeTarget = 0;
    int fadeLength = 1, fadePosition = 0;
    Change change = Change::crossfade;
    bool fading = false, inPhase = false;
};
}
