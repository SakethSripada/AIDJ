#include "dsp/devices/timegate/TimeGatePattern.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace spritz::dsp::timegate
{
namespace
{
using Points = std::vector<CurvePoint>;

/** Falls behind by `drop` over each of `count` equal windows, then catches up at once. */
Points slowWindows (int count, double drop)
{
    Points points;

    for (int i = 0; i < count; ++i)
    {
        points.push_back ({ (double) i / count, 0.0 });
        points.push_back ({ (double) (i + 1) / count, drop / count });
    }

    return points;
}

/** From `start`, plays a slice again and again until the end of the pattern. */
Points repeats (double start, double slice)
{
    Points points { { 0.0, 0.0 } };
    double behind = 0;

    for (double x = start + slice; x < 1.0 - 1.0e-9; x += slice)
    {
        points.push_back ({ x, behind });
        behind += slice;
        points.push_back ({ x, behind });
    }

    points.push_back ({ 1.0, behind });
    return points;
}

/** Follows a smooth function. Each line is bent so that its slope runs into the next one's,
    which keeps the pitch from moving in steps. */
template <typename Function>
Points follow (double start, double end, int count, Function&& function)
{
    Points points;
    const double step = (end - start) / count, small = step * 1.0e-3;

    for (int i = 0; i <= count; ++i)
    {
        const double x = start + i * step;
        CurvePoint point { x, function (x) };

        if (i < count)
        {
            const double from = (function (x + small) - function (x)) / small;
            const double to = (function (x + step) - function (x + step - small)) / small;

            if (from * to > 0.0)
                point.tension = std::clamp (std::log (to / from) / 8.0, -1.0, 1.0);
        }

        points.push_back (point);
    }

    return points;
}

/** Each character is one step: x is open, anything else is closed. */
Points steps (std::string_view rhythm, double openShare = 1.0)
{
    Points points;
    const double width = 1.0 / (double) rhythm.size();

    for (std::size_t i = 0; i < rhythm.size(); ++i)
    {
        const double start = (double) i * width, level = rhythm[i] == 'x' ? 1.0 : 0.0;
        points.push_back ({ start, level });
        points.push_back ({ start + width * openShare, level });

        if (openShare < 1.0)
        {
            points.push_back ({ start + width * openShare, 0.0 });
            points.push_back ({ start + width, 0.0 });
        }
    }

    return points;
}

/** The shape of a compressor pumping on every beat. */
Points pump (int count)
{
    Points points;

    for (int i = 0; i < count; ++i)
    {
        points.push_back ({ (double) i / count, 0.0, -0.3 });
        points.push_back ({ (i + 0.7) / count, 1.0 });
        points.push_back ({ (double) (i + 1) / count, 1.0 });
    }

    return points;
}

Points joined (Points a, const Points& b)
{
    a.insert (a.end(), b.begin(), b.end());
    return a;
}

/** Half as long a slice each time: 1/2, 1/4, 1/8 and so on down to 1/64. */
Points accelerating()
{
    Points points { { 0.0, 0.0 } };
    double behind = 0, x = 0.25, slice = 0.25;

    while (slice >= 1.0 / 64.0 && x < 1.0)
    {
        for (int i = 0; i < 2 && x < 1.0; ++i, x += slice)
        {
            points.push_back ({ x, behind });
            behind = x;
            points.push_back ({ x, behind });
        }

        slice = std::max (slice * 0.5, 1.0 / 64.0);
    }

    points.push_back ({ 1.0, behind });
    return points;
}

PatternBank build()
{
    const auto slowDown = [] (double start, double length)
    {
        return joined ({ { 0.0, 0.0 } }, follow (start, start + length, 16, [=] (double x) { return (x - start) * (x - start) / (2.0 * length); }));
    };

    const auto speedUp = follow (0.0, 0.5, 16, [] (double x) { return x - x * x; });
    const auto wobble = [] (double depth, double cycles)
    {
        return follow (0.0, 1.0, (int) (cycles * 32), [=] (double x) { return depth * (0.5 - 0.5 * std::cos (2.0 * std::numbers::pi * cycles * x)); });
    };

    return
    {{
        Pattern::make ("Straight", {}, {}),
        Pattern::make ("Slow Start", { { 0, 0 }, { 0.5, 0.25 }, { 0.5, 0 } }, {}),
        Pattern::make ("Slow End", { { 0, 0 }, { 0.5, 0 }, { 1, 0.25 } }, {}),
        Pattern::make ("Slow Halves", slowWindows (2, 0.5), {}),
        Pattern::make ("Slow Quarters", slowWindows (4, 0.5), {}),
        Pattern::make ("Slow Triplets", slowWindows (3, 1.0 / 3.0), {}),
        Pattern::make ("Reverse", { { 0, 0 }, { 1, 2 } }, {}),
        Pattern::make ("Reverse Half", { { 0, 0 }, { 0.5, 0 }, { 1, 1 } }, {}),
        Pattern::make ("Reverse End", { { 0, 0 }, { 0.75, 0 }, { 1, 0.5 } }, {}),
        Pattern::make ("Repeat 1/2", repeats (0, 0.5), {}),
        Pattern::make ("Repeat 1/4", repeats (0, 0.25), {}),
        Pattern::make ("Repeat 1/8", repeats (0, 0.125), {}),
        Pattern::make ("Repeat 1/16", repeats (0, 0.0625), {}),
        Pattern::make ("Repeat 1/3", repeats (0, 1.0 / 3.0), {}),
        Pattern::make ("Fill 1/16", repeats (0.75, 0.0625), {}),
        Pattern::make ("Fill 1/32", repeats (0.75, 0.03125), {}),
        Pattern::make ("Roll Up", accelerating(), {}),
        Pattern::make ("Tape Stop", slowDown (0.0, 1.0), {}),
        Pattern::make ("Tape Stop End", slowDown (0.5, 0.5), {}),
        Pattern::make ("Tape Start", joined (speedUp, { { 0.5, 0 } }), {}),
        Pattern::make ("Scratch", wobble (0.06, 8), {}),
        Pattern::make ("Slow Wobble", wobble (0.01, 2), {}),
        Pattern::make ("Gate 1/8", {}, steps ("xxxxxxxx", 0.5)),
        Pattern::make ("Gate 1/16", {}, steps ("xxxxxxxxxxxxxxxx", 0.5)),
        Pattern::make ("Gate Triplets", {}, steps ("xxxxxxxxxxxx", 0.5)),
        Pattern::make ("Gate Syncopated", {}, steps ("x.xx.xx.x.xx.x.x")),
        Pattern::make ("Gate Offbeat", {}, steps (".x.x.x.x")),
        Pattern::make ("Pump 1/4", {}, pump (4)),
        Pattern::make ("Pump 1/8", {}, pump (8)),
        Pattern::make ("Fade In", {}, { { 0, 0, 0.2 }, { 1, 1 } }),
        Pattern::make ("Fade Out", {}, { { 0, 1, -0.2 }, { 1, 0 } }),
        Pattern::make ("Choked Repeat", repeats (0, 0.0625), steps ("xxxxxxxxxxxxxxxx", 0.6)),
    }};
}
}

const PatternBank& factoryPatterns()
{
    static const PatternBank bank = build();
    return bank;
}
}
