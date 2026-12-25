#pragma once

#include "dsp/core/Math.h"

namespace spritz::dsp
{
/** A first-order shelf or tilt. invert() gives settings that undo it exactly, which makes it
    suitable for shaping a signal before a nonlinearity and restoring its balance after. */
class Shelf
{
public:
    struct Settings
    {
        double low = 1, high = 1;       // gains at the two ends
        double g = 0.1;                 // prewarped frequency of the pole
        double c = 0.1 / 1.1;

        static Settings make (double low, double high, double g)    { return { low, high, g, g / (1.0 + g) }; }

        /** Unity gain in the lows, `gain` in the highs, turning over at hz. */
        static Settings highShelf (double hz, double gain, double sampleRate)
        {
            return make (1.0, gain, std::tan (pi * hz / sampleRate));
        }

        /** `gain` in the highs, its reciprocal in the lows and unity at the center, which is
            given as tan (pi * hz / sampleRate) so that the gain can change at every sample. */
        static Settings tilt (double prewarpedCenter, double gain)
        {
            return make (1.0 / gain, gain, prewarpedCenter * gain);
        }

        Settings invert() const         { return make (1.0 / low, 1.0 / high, g * low / high); }
    };

    void reset()                        { state = 0; }

    double process (double x, const Settings& s)
    {
        const double step = (x - state) * s.c, lowPassed = state + step;
        state = lowPassed + step;
        return s.low * lowPassed + s.high * (x - lowPassed);
    }

private:
    double state = 0;
};
}
