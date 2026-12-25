#pragma once

#include "dsp/core/Math.h"

namespace spritz::dsp
{
/** The modified Bessel function of the first kind, order zero. */
inline double besselI0 (double x)
{
    double sum = 1, term = 1;

    for (int k = 1; k < 100 && term > sum * 1.0e-17; ++k)
    {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
    }

    return sum;
}

/** The ideal low-pass at half the sample rate, x in samples. */
inline double sinc (double x)
{
    return std::abs (x) < 1.0e-12 ? 1.0 : std::sin (pi * x) / (pi * x);
}

/** The window shape that gives a windowed sinc the requested stopband. */
inline double kaiserBeta (double attenuationDb)
{
    if (attenuationDb > 50.0)
        return 0.1102 * (attenuationDb - 8.7);

    return attenuationDb > 21.0 ? 0.5842 * std::pow (attenuationDb - 21.0, 0.4) + 0.07886 * (attenuationDb - 21.0) : 0.0;
}

/** t runs from -1 to 1 across the window. */
inline double kaiserWindow (double t, double beta)
{
    return std::abs (t) < 1.0 ? besselI0 (beta * std::sqrt (1.0 - t * t)) / besselI0 (beta) : 0.0;
}
}
