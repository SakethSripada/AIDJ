#pragma once

#include <cmath>

namespace spritz::dsp
{
/** An exponential curve through (0, 0) and (1, 1). A bend of 0 is a straight line, positive
    values start fast and settle, negative ones start slowly. Useful bends lie within ±10. */
inline double exponentialCurve (double x, double bend)
{
    return std::abs (bend) < 1.0e-4 ? x : std::expm1 (-bend * x) / std::expm1 (-bend);
}
}
