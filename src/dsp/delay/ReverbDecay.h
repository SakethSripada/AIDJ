#pragma once

#include "dsp/core/Math.h"
#include <array>

namespace spritz::dsp
{
/** How long a reverb takes to fall by 60 dB, across the spectrum. */
struct DecayTimes
{
    double seconds = 2.0;                       // in the middle of the spectrum
    double lowRatio = 1.0, lowHz = 250;         // multiplies the time well below lowHz
    double highRatio = 0.5, highHz = 5000;      // multiplies the time well above highHz

    /** The gain a path of this length must have for its sound to decay on schedule. */
    double gainFor (double pathSeconds) const   { return std::pow (10.0, -3.0 * pathSeconds / seconds); }
};

/** One loss filter per recirculating path: a gain, a low shelf and a high shelf, each first
    order. Every path loses the same number of decibels per second at every frequency,
    whatever its length, so the whole tail fades evenly. Coefficients glide to new settings. */
template <std::size_t numPaths>
class DecayFilters
{
public:
    void reset()
    {
        lowState.fill (0);
        highState.fill (0);
        now = goal;
        moving = false;
    }

    /** The shelves account for `pathSamples` of delay and the gain for `gainSamples`, which is
        less when part of a path has a gain of its own. */
    void setDecay (const DecayTimes& decay, const std::array<int, numPaths>& pathSamples,
                   const std::array<int, numPaths>& gainSamples, double sampleRate)
    {
        const double perSecond = -60.0 / decay.seconds;

        for (std::size_t i = 0; i < numPaths; ++i)
        {
            const double seconds = pathSamples[i] / sampleRate;
            const auto shelfGain = [&] (double ratio)
            {
                return std::pow (10.0, std::clamp (perSecond * seconds * (1.0 / ratio - 1.0), -80.0, 80.0) * 0.05);
            };

            const double low = shelfGain (decay.lowRatio), high = shelfGain (decay.highRatio);
            goal.gain[i] = (float) decay.gainFor (gainSamples[i] / sampleRate);
            goal.low[i] = (float) (low - 1.0);
            goal.high[i] = (float) (high - 1.0);

            // The corner is where each shelf has half its decibels.
            goal.lowPole[i] = pole (decay.lowHz / std::sqrt (low), sampleRate);
            goal.highPole[i] = pole (decay.highHz * std::sqrt (high), sampleRate);
        }

        moving = true;
    }

    /** No loss at all, for holding the sound for ever. */
    void setLossless()
    {
        goal.gain.fill (1);
        goal.low.fill (0);
        goal.high.fill (0);
        moving = true;
    }

    /** Moves the coefficients some of the way to their goal. Call it at a steady rate. */
    void glide (float coefficient)
    {
        if (! moving)
            return;

        float farthest = 0;
        const auto step = [&] (Lanes& a, const Lanes& b)
        {
            for (std::size_t i = 0; i < numPaths; ++i)
            {
                a[i] += (b[i] - a[i]) * coefficient;
                farthest = std::max (farthest, std::abs (b[i] - a[i]));
            }
        };

        step (now.gain, goal.gain);
        step (now.low, goal.low);
        step (now.high, goal.high);
        step (now.lowPole, goal.lowPole);
        step (now.highPole, goal.highPole);

        if (farthest < 1.0e-5f)
        {
            now = goal;
            moving = false;
        }
    }

    /** One sample of every path. */
    void process (std::array<float, numPaths>& x)
    {
        for (std::size_t i = 0; i < numPaths; ++i)
        {
            const float lowStep = (x[i] - lowState[i]) * now.lowPole[i];
            const float lowPart = lowStep + lowState[i];
            lowState[i] = lowPart + lowStep;
            const float shelved = x[i] + now.low[i] * lowPart;

            const float highStep = (shelved - highState[i]) * now.highPole[i];
            const float belowHigh = highStep + highState[i];
            highState[i] = belowHigh + highStep;
            x[i] = now.gain[i] * (shelved + now.high[i] * (shelved - belowHigh));
        }
    }

private:
    using Lanes = std::array<float, numPaths>;

    struct Coefficients { Lanes gain {}, low {}, high {}, lowPole {}, highPole {}; };

    static float pole (double hz, double sampleRate)
    {
        const double g = std::tan (pi * std::clamp (hz, 1.0, sampleRate * 0.49) / sampleRate);
        return (float) (g / (1.0 + g));
    }

    Coefficients now, goal;
    Lanes lowState {}, highState {};
    bool moving = false;
};
}
