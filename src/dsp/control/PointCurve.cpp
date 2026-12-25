#include "dsp/control/PointCurve.h"
#include "dsp/control/Curve.h"
#include "dsp/core/Numbers.h"
#include <algorithm>
#include <cmath>

namespace spritz::dsp
{
namespace
{
/** How strongly the furthest bend curves, as exponentialCurve() counts it. */
constexpr double strongestBend = 8;

/** Sixteenths and thirds are clearer as fractions than as rounded decimals. */
std::string printPlace (double at)
{
    if (const double x = at * 10000; std::abs (x - std::round (x)) < 1.0e-6) return printNumber (at, 4);

    for (int divisor : { 3, 6, 12, 32, 64, 7, 9, 24, 48, 96 })
        if (const double x = at * divisor; std::abs (x - std::round (x)) < 1.0e-9)
            return std::to_string (std::lround (x)) + "/" + std::to_string (divisor);

    return printNumber (at, 5);
}
}

PointCurve::PointCurve (std::vector<Point> points) : list (std::move (points))
{
    std::stable_sort (list.begin(), list.end(), [] (auto& a, auto& b) { return a.at < b.at; });
}

PointCurve::Parsed PointCurve::parse (std::string_view text, float min, float max)
{
    std::vector<Point> points;

    for (text = trimmed (text); ! text.empty(); text = trimmed (text))
    {
        const auto word = text.substr (0, text.find (' '));
        text.remove_prefix (word.size());
        const auto wrong = [&] (const std::string& what) { return Parsed { {}, "'" + std::string (word) + "' " + what }; };

        const auto equals = word.find ('=');
        if (equals == std::string_view::npos) return wrong ("has no value; write points like .5=1, .5=1~.3 or .5=1_");

        const auto at = readNumber (word.substr (0, equals));
        if (! at || *at < 0 || *at > 1) return wrong ("has no place from 0 to 1 in front");

        auto rest = word.substr (equals + 1);
        const auto value = takeNumber (rest);
        if (! value || *value < min || *value > max)
            return wrong ("needs a value from " + printNumber (min, 2) + " to " + printNumber (max, 2));

        Point point { *at, (float) *value, 0 };

        if (rest == "_")
            point.bend = 1;
        else if (rest.starts_with ('~'))
        {
            const auto bend = readNumber (rest.substr (1));
            if (! bend || *bend < -1 || *bend > 1) return wrong ("bends by something outside -1 to 1");
            point.bend = (float) *bend;
        }
        else if (! rest.empty())
            return wrong ("has something after its value");

        points.push_back (point);
    }

    if (points.empty()) return { {}, "a curve needs at least one point, such as 0=1" };
    if (points.size() > maxPoints) return { {}, "a curve has at most " + std::to_string (maxPoints) + " points" };
    return { PointCurve (std::move (points)), {} };
}

std::string PointCurve::toString() const
{
    std::string text;

    for (auto& p : list)
    {
        text += (text.empty() ? "" : " ") + printPlace (p.at) + "=" + printNumber (p.value, 3);
        if (p.bend >= 1)                                text += "_";
        else if (printNumber (p.bend, 3) != "0")        text += "~" + printNumber (p.bend, 3);
    }

    return text;
}

float PointCurve::valueAt (double place) const
{
    if (list.empty()) return 0;

    const auto next = std::upper_bound (list.begin(), list.end(), place, [] (double x, auto& p) { return x < p.at; });
    if (next == list.begin()) return next->value;

    const auto& from = *(next - 1);
    if (next == list.end() || from.bend >= 1) return from.value;

    const double share = (place - from.at) / (next->at - from.at);
    return from.value + (next->value - from.value) * (float) exponentialCurve (share, -strongestBend * (double) from.bend);
}
}
