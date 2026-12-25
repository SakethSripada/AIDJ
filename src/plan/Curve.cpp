#include "plan/Curve.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace spritz::plan
{
using Unit = engine::ParamInfo::Unit;
using Shape = Curve::Shape;

double glideValue (double from, double to, double x, Shape shape, Unit unit)
{
    if (x >= 1)                         return to;
    if (x <= 0 || shape == Shape::jump) return from;

    const bool isGain = unit == Unit::gain, fromOrToSilence = from <= 0 || to <= 0;
    constexpr double quarter = std::numbers::pi / 2;

    if (shape == Shape::smooth)         x = x * x * (3 - 2 * x);
    if (shape == Shape::exponential)    x = x * x;

    if (isGain && shape == Shape::glide && fromOrToSilence)
        return from <= 0 ? to * std::sin (x * quarter) : from * std::cos (x * quarter);

    // Volume that starts and ends slowly is meant for fades by hand, where the gain is what moves.
    const bool isEvenInRatio = ! fromOrToSilence && (unit == Unit::hertz || (isGain && shape != Shape::smooth));
    return isEvenInRatio ? from * std::pow (to / from, x) : from + (to - from) * x;
}

std::optional<engine::LanePoint::Curve> engineCurve (double from, double to, Shape shape, Unit unit)
{
    using Native = engine::LanePoint::Curve;
    const bool fromOrToSilence = from <= 0 || to <= 0;

    switch (shape)
    {
        case Shape::jump:           return Native::hold;
        case Shape::exponential:    return {};
        case Shape::smooth:         return unit == Unit::hertz ? std::nullopt : std::optional (Native::smooth);
        case Shape::glide:          break;
    }

    if (unit == Unit::gain && fromOrToSilence)          return from <= 0 ? Native::equalPowerIn : Native::equalPowerOut;
    if (unit == Unit::gain || unit == Unit::hertz)      return fromOrToSilence ? Native::linear : Native::geometric;
    return Native::linear;
}

float Curve::valueAt (double bar, Unit unit) const
{
    double value = first;

    for (const auto& step : steps)
    {
        if (bar < step.startBar) break;
        const double length = step.endBar - step.startBar;
        value = glideValue (value, step.value, length > 0 ? (bar - step.startBar) / length : 1.0, step.shape, unit);
    }

    return (float) value;
}
}
