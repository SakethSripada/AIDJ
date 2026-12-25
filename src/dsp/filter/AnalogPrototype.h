#pragma once

#include "dsp/core/Math.h"

namespace spritz::dsp
{
/** A second-order (or first-order) analog filter with its frequency normalized to 1:
    H(s) = (n2 s² + n1 s + n0) / (d2 s² + d1 s + d0). */
struct AnalogSection
{
    double n2 = 0, n1 = 0, n0 = 1;
    double d2 = 0, d1 = 0, d0 = 1;

    /** |H|² at the given multiple of the filter's own frequency. */
    double magnitudeSquared (double x) const
    {
        const double xx = x * x;
        const double nr = n0 - n2 * xx, dr = d0 - d2 * xx;
        return (nr * nr + n1 * n1 * xx) / (dr * dr + d1 * d1 * xx);
    }

    static AnalogSection lowPass (double q)     { return { 0, 0, 1, 1, 1 / q, 1 }; }
    static AnalogSection highPass (double q)    { return { 1, 0, 0, 1, 1 / q, 1 }; }
    static AnalogSection bandPass (double q)    { return { 0, 1 / q, 0, 1, 1 / q, 1 }; }
    static AnalogSection notch (double q)       { return { 1, 0, 1, 1, 1 / q, 1 }; }
    static AnalogSection onePoleLowPass()       { return { 0, 0, 1, 0, 1, 1 }; }
    static AnalogSection onePoleHighPass()      { return { 0, 1, 0, 0, 1, 1 }; }

    static AnalogSection bell (double db, double q)
    {
        const double a = std::pow (10.0, db / 40.0);
        return { 1, a / q, 1, 1, 1 / (a * q), 1 };
    }

    static AnalogSection lowShelf (double db, double q)
    {
        const double a = std::pow (10.0, db / 40.0), b = std::sqrt (a) / q;
        return { a, a * b, a * a, a, b, 1 };
    }

    static AnalogSection highShelf (double db, double q)
    {
        const double a = std::pow (10.0, db / 40.0), b = std::sqrt (a) / q;
        return { a * a, a * b, a, 1, b, a };
    }

    /** Lifts the highs by half the amount and lowers the lows by the other half. */
    static AnalogSection tilt (double db, double q)
    {
        const double a = std::pow (10.0, db / 40.0), b = std::sqrt (a) / q;
        return { a, b, 1, 1, b, a };
    }
};
}
