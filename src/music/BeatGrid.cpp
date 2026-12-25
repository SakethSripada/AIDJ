#include "music/BeatGrid.h"
#include <algorithm>
#include <cmath>

namespace spritz
{
namespace
{
/** The index of the first of the two anchors whose line applies at a value of `member`. */
std::size_t lineAt (const std::vector<BeatGrid::Anchor>& anchors, double BeatGrid::Anchor::* member, double value)
{
    const auto after = std::upper_bound (anchors.begin() + 1, anchors.end() - 1, value,
                                         [member] (double v, const BeatGrid::Anchor& a) { return v < a.*member; });
    return (std::size_t) (after - anchors.begin()) - 1;
}

/** Written so that it is exact at both anchors. */
double along (double x, double x0, double x1, double y0, double y1)
{
    return x == x1 ? y1 : y0 + (x - x0) * ((y1 - y0) / (x1 - x0));
}
}

BeatGrid::BeatGrid() : anchors { { 0, 0 }, { 1, 0.5 } } {}

BeatGrid BeatGrid::steady (double firstDownbeatSeconds, double bpm)
{
    if (! (bpm > 0) || ! std::isfinite (bpm) || ! std::isfinite (firstDownbeatSeconds))
        return {};

    // The second anchor lies far away, so that rounding it doesn't touch the tempo.
    constexpr double farBeat = 1024;
    return fromAnchors ({ { 0, firstDownbeatSeconds }, { farBeat, firstDownbeatSeconds + farBeat * 60.0 / bpm } });
}

BeatGrid BeatGrid::fromAnchors (std::vector<Anchor> points)
{
    const auto isFinite = [] (const Anchor& a) { return std::isfinite (a.beat) && std::isfinite (a.seconds); };
    const auto doesNotRise = [] (const Anchor& a, const Anchor& b) { return ! (b.beat > a.beat && b.seconds > a.seconds); };

    if (points.size() < 2 || ! std::all_of (points.begin(), points.end(), isFinite)
        || std::adjacent_find (points.begin(), points.end(), doesNotRise) != points.end())
        return {};

    BeatGrid grid;
    grid.anchors = std::move (points);
    grid.valid = true;
    return grid;
}

double BeatGrid::secondsAt (double beat) const
{
    const auto i = lineAt (anchors, &Anchor::beat, beat);
    const auto &a = anchors[i], &b = anchors[i + 1];
    return along (beat, a.beat, b.beat, a.seconds, b.seconds);
}

double BeatGrid::beatAt (double seconds) const
{
    const auto i = lineAt (anchors, &Anchor::seconds, seconds);
    const auto &a = anchors[i], &b = anchors[i + 1];
    return along (seconds, a.seconds, b.seconds, a.beat, b.beat);
}

double BeatGrid::bpmAt (double beat) const
{
    const auto i = lineAt (anchors, &Anchor::beat, beat);
    const auto &a = anchors[i], &b = anchors[i + 1];
    return 60.0 * (b.beat - a.beat) / (b.seconds - a.seconds);
}

double BeatGrid::bpm() const
{
    // The tempo that the most time is spent close to. A drummer wavers by about half a percent.
    constexpr double tolerance = 0.005;
    double best = 120, longest = 0;

    for (std::size_t i = 0; i + 1 < anchors.size(); ++i)
    {
        const double candidate = bpmAt (anchors[i].beat);
        double beats = 0, seconds = 0;

        for (std::size_t j = 0; j + 1 < anchors.size(); ++j)
        {
            if (std::abs (bpmAt (anchors[j].beat) / candidate - 1.0) <= tolerance)
            {
                beats += anchors[j + 1].beat - anchors[j].beat;
                seconds += anchors[j + 1].seconds - anchors[j].seconds;
            }
        }

        if (seconds > longest)
        {
            longest = seconds;
            best = 60.0 * beats / seconds;
        }
    }

    return best;
}

BeatGrid BeatGrid::shiftedBy (double seconds) const
{
    auto result = *this;
    for (auto& a : result.anchors) a.seconds += seconds;
    return result;
}

BeatGrid BeatGrid::withDownbeatMoved (int beats) const
{
    auto result = *this;
    for (auto& a : result.anchors) a.beat -= beats;
    return result;
}

BeatGrid BeatGrid::scaled (double factor) const
{
    auto result = *this;
    if (! (factor > 0)) return result;
    for (auto& a : result.anchors) a.beat *= factor;
    return result;
}
}
