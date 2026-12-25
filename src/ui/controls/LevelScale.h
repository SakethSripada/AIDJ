#pragma once

#include <array>
#include <algorithm>

namespace spritz::ui
{
/** The travel of a fader in decibels. Meters use the same scale so that cap and level line up. */
struct LevelScale
{
    struct Point { double db, fraction; };

    static constexpr std::array<Point, 8> points {{ { -100, 0.0 }, { -60, 0.02 }, { -36, 0.21 }, { -24, 0.38 }, { -12, 0.62 }, { -6, 0.76 }, { 0, 0.88 }, { 6, 1.0 } }};

    static constexpr double fractionOf (double db)
    {
        db = std::clamp (db, points.front().db, points.back().db);
        for (std::size_t i = 1; i < points.size(); ++i)
            if (db <= points[i].db)
                return points[i - 1].fraction + (db - points[i - 1].db) / (points[i].db - points[i - 1].db) * (points[i].fraction - points[i - 1].fraction);
        return 1.0;
    }

    static constexpr double decibelsAt (double fraction)
    {
        fraction = std::clamp (fraction, 0.0, 1.0);
        for (std::size_t i = 1; i < points.size(); ++i)
            if (fraction <= points[i].fraction)
                return points[i - 1].db + (fraction - points[i - 1].fraction) / (points[i].fraction - points[i - 1].fraction) * (points[i].db - points[i - 1].db);
        return points.back().db;
    }
};
}
