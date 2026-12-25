#pragma once

#include "dsp/nonlinear/Curves.h"

namespace spritz::dsp
{
/** The saturation inside a feedback loop. Quiet sound passes through untouched at unity
    gain; above a knee it bends toward a ceiling, which is what lets feedback go over 100%.
    Drive lowers the knee and the ceiling.

    Antiderivative antialiasing is applied to the difference between output and input rather
    than to the output, so it can't dull the part of the signal that isn't being bent. That
    leaves loud sound near Nyquist partly unbent, so the ceiling is also enforced directly. */
class LoopSaturator
{
public:
    void reset()        { previous = 0; }

    /** drive is 0 to 1. */
    float process (float input, float drive)
    {
        const double x = input, last = previous;
        previous = x;

        const double knee = 1.0 - drive, ceiling = 1.6 - 1.25 * drive;

        if (std::abs (x) <= knee && std::abs (last) <= knee)
            return input;

        // The curve scaled so that it levels off at the ceiling.
        const curves::Clip curve { (float) (1.0 - knee / ceiling) };
        const double step = x - last, midpoint = 0.5 * (x + last);
        const double average = std::abs (step) < 1.0e-4
                                 ? ceiling * curve.value ((float) (midpoint / ceiling))
                                 : ceiling * ceiling * (curve.integral (x / ceiling) - curve.integral (last / ceiling)) / step;
        return (float) std::clamp (x + average - midpoint, -ceiling, ceiling);
    }

private:
    double previous = 0;
};
}
