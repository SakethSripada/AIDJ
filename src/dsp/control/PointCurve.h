#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace spritz::dsp
{
/** A curve through points, written as "0=-1 .25=1~.5 3/4=.2_ 1=-1": a place from 0 to 1 and a value
    for each point, where ~ bends the way to the next point and _ holds the value until then. The same
    signs are used for automation (see notation/Curve.h). */
class PointCurve
{
public:
    static constexpr std::size_t maxPoints = 64;

    struct Point
    {
        double at = 0;                  // 0 to 1
        float value = 0;
        float bend = 0;                 // -1 to 1: above 0 starts slowly, below 0 starts fast. 1 holds the value

        bool operator== (const Point&) const = default;
    };


    PointCurve() = default;
    explicit PointCurve (std::vector<Point>);

    struct Parsed;
    static Parsed parse (std::string_view, float min = -1, float max = 1);
    std::string toString() const;

    /** In the order of their places. */
    const std::vector<Point>& points() const        { return list; }

    /** Before the first point and after the last one the value stands still. Audio thread too. */
    float valueAt (double place) const;

    bool operator== (const PointCurve&) const = default;

private:
    std::vector<Point> list;
};

struct PointCurve::Parsed
{
    PointCurve curve;
    std::string error {};               // empty when the text is right
};
}
