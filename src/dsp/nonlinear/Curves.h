#pragma once

#include "dsp/core/FastMath.h"
#include "dsp/core/Math.h"

/** Memoryless saturation curves. Each has a slope of 1 at zero, and all but the
    asymmetrical diode level off at 1. value() is the curve and integral() its
    antiderivative, which antiderivative antialiasing needs in double precision. */
namespace spritz::dsp
{
enum class Curve { tanh, soft, arctan, diode, clip, fold };

namespace curves
{
struct Tanh
{
    float value (float x) const             { return fastTanh (x); }
    double integral (double x) const        { return fastLogCosh (x); }
};

/** The cubic x - 4x^3/27, which meets its ceiling at 1.5 with a slope of zero. */
struct Soft
{
    float value (float x) const
    {
        const float c = std::min (1.5f, std::max (-1.5f, x));
        return c - (4.0f / 27.0f) * c * c * c;
    }

    double integral (double x) const
    {
        const double a = std::abs (x), c = std::min (a, 1.5), c2 = c * c;
        return c2 * (0.5 - c2 / 27.0) + (a - c);
    }
};

struct Arctan
{
    float value (float x) const             { return (float) (2.0 / pi) * fastAtan ((float) (pi / 2.0) * x); }

    double integral (double x) const
    {
        const double u = pi / 2.0 * x;
        return (2.0 / pi) * x * std::atan (u) - (2.0 / (pi * pi)) * std::log1p (u * u);
    }
};

/** Exponential knees. The negative half is driven `ratio` times harder, so it levels off at 1 / ratio. */
struct Diode
{
    float ratio = 1;

    float value (float x) const
    {
        const float k = x < 0.0f ? ratio : 1.0f;
        return std::copysign ((1.0f - fastExp (-k * std::abs (x))) / k, x);
    }

    double integral (double x) const
    {
        const double k = x < 0.0 ? ratio : 1.0, a = k * std::abs (x);
        return (a + fastDecay (-a) - 1.0) / (k * k);
    }
};

/** Exactly linear up to 1 - softness, then a tanh knee. A softness of zero is a hard clip. */
struct Clip
{
    float softness = 0;

    float value (float x) const
    {
        const float a = std::abs (x), width = std::max (softness, narrowest), threshold = 1.0f - width;
        const float knee = threshold + width * fastTanh (std::max (0.0f, a - threshold) / width);
        return std::copysign (a <= threshold ? a : knee, x);
    }

    double integral (double x) const
    {
        const double a = std::abs (x), width = std::max (softness, narrowest), threshold = 1.0 - width;

        const double excess = std::max (0.0, a - threshold);
        const double knee = threshold * (0.5 * threshold + excess) + width * width * fastLogCosh (excess / width);
        return a <= threshold ? 0.5 * a * a : knee;
    }

    static constexpr float narrowest = 1.0e-4f;     // keeps the knee's formula finite
};

/** Folds back on itself, adding more harmonics the harder it is driven. */
struct Fold
{
    float value (float x) const             { return std::sin (x); }
    double integral (double x) const        { return -std::cos (x); }
};
}

/** Calls function with the object that implements a curve. `shape` is the clip's softness or
    the diode's ratio, and is ignored by the others. */
template <typename Function>
auto withCurve (Curve curve, float shape, Function&& function)
{
    switch (curve)
    {
        case Curve::soft:       return function (curves::Soft {});
        case Curve::arctan:     return function (curves::Arctan {});
        case Curve::diode:      return function (curves::Diode { shape });
        case Curve::clip:       return function (curves::Clip { shape });
        case Curve::fold:       return function (curves::Fold {});
        case Curve::tanh:       break;
    }

    return function (curves::Tanh {});
}
}
