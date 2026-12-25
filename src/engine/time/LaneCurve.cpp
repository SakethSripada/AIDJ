#include "engine/time/LaneCurve.h"
#include <algorithm>
#include <cmath>

namespace spritz::engine
{
namespace
{
constexpr float silence = 0.001f;                       // -60 dB, where equal ratios have to begin
constexpr float halfPi = 1.57079632679f;

float between (const LanePoint& a, const LanePoint& b, float t)
{
    switch (a.curve)
    {
        case LanePoint::Curve::hold:            return a.value;
        case LanePoint::Curve::linear:          break;
        case LanePoint::Curve::smooth:          return a.value + (b.value - a.value) * t * t * (3 - 2 * t);
        case LanePoint::Curve::equalPowerIn:    return a.value + (b.value - a.value) * std::sin (t * halfPi);
        case LanePoint::Curve::equalPowerOut:   return b.value + (a.value - b.value) * std::cos (t * halfPi);

        case LanePoint::Curve::geometric:
            if (a.value < 0 || b.value < 0) break;
            const float from = std::max (a.value, silence), to = std::max (b.value, silence);
            return from * std::pow (to / from, t);
    }

    return a.value + (b.value - a.value) * t;
}
}

float valueOf (const Lane& lane, double frame, double glideFrames)
{
    const auto& points = lane.points;
    if (points.empty()) return 0;

    const auto after = std::upper_bound (points.begin(), points.end(), frame, [] (double f, const LanePoint& p) { return f < (double) p.at; });
    if (after == points.begin()) return points.front().value;

    const auto& a = *(after - 1);
    float value = after == points.end() ? a.value : between (a, *after, (float) ((frame - (double) a.at) / (double) (after->at - a.at)));

    // Whatever stepped a moment ago isn't there completely yet.
    for (auto p = after - 1; p != points.begin() && frame - (double) p->at < glideFrames; --p)
    {
        const float before = between (*(p - 1), *p, 1);
        value -= (p->value - before) * (float) (1 - (frame - (double) p->at) / glideFrames);
    }

    return value;
}
}
