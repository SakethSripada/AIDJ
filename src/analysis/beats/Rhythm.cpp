#include "Rhythm.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace spritz::analysis
{
namespace
{
/** Calls `use (index, seconds)` for each beat, moved by a part of one, from a time to another. */
template <class Use>
void forEachBeat (const BeatGrid& grid, double offset, double from, double to, Use&& use)
{
    const double first = std::ceil (grid.beatAt (from)) + offset;
    for (std::size_t i = 0; grid.secondsAt (first + (double) i) < to; ++i) use (i, grid.secondsAt (first + (double) i));
}

float bassNear (const OnsetCurve& curve, double seconds)
{
    const auto frame = std::llround (seconds * OnsetCurve::rate);
    return frame >= 0 && frame < (std::int64_t) curve.kicks.size() ? curve.kicks[(std::size_t) frame] : 0.0f;
}
}

double offsetToAttacks (const OnsetCurve& curve, const BeatGrid& grid, double from, double to)
{
    // How high the curve is on average at each part of a beat, a quarter of a millisecond apart.
    constexpr double wide = 0.004, narrow = 0.0005, clearly = 1.15;
    const auto parts = (std::size_t) (60 / grid.bpm() * OnsetCurve::rate);
    std::vector<double> heights (parts, 0.0);

    forEachBeat (grid, 0, from, to, [&] (std::size_t, double seconds)
    {
        const double first = seconds * OnsetCurve::rate;
        for (std::size_t i = 0; i < parts; ++i)
        {
            const auto frame = std::llround (first + (double) i);
            if (frame >= 0 && frame < (std::int64_t) curve.all.size()) heights[i] += curve.all[(std::size_t) frame];
        }
    });

    // Hands vary by a few milliseconds, so the peak is looked for in a wide window first.
    const auto around = [&] (std::size_t at, double reach)
    {
        const auto frames = (std::size_t) (reach * OnsetCurve::rate);
        double sum = 0;
        for (std::size_t k = 0; k <= 2 * frames; ++k) sum += heights[(at + parts - frames + k) % parts];
        return sum;
    };

    const auto near = (std::size_t) (0.01 * OnsetCurve::rate);
    double here = 0, highest = 0;
    std::size_t best = 0;
    for (std::size_t i = 0; i < parts; ++i)
    {
        const double height = around (i, wide);
        if (i <= near || i + near >= parts) here = std::max (here, height);
        if (height > highest) { highest = height; best = i; }
    }
    if (highest < clearly * here) return 0;

    const auto coarse = best;
    double sharpest = 0;
    for (std::size_t k = 0; k <= 2 * near; ++k)
    {
        const auto i = (coarse + parts - near + k) % parts;
        if (const double height = around (i, narrow); height > sharpest) { sharpest = height; best = i; }
    }
    return (double) best / (double) parts;
}

double countingFromSnares (const OnsetCurve& curve, const BeatGrid& grid, double from, double to)
{
    // Only from about 78 to 100 BPM, and twice that, is there a question.
    constexpr double slowest = 78, fastest = 100;
    const double bpm = grid.bpm();
    const bool isFast = bpm > 2 * slowest && bpm < 2 * fastest;
    if (! isFast && ! (bpm > slowest && bpm < fastest)) return 1;

    constexpr double near = 0.01;
    const auto fast = isFast ? grid : grid.scaled (2);
    std::array<double, 4> attacks {}, bass {};
    forEachBeat (fast, 0, from, to, [&] (std::size_t i, double seconds)
    {
        const auto peak = OnsetCurve::peakNear (curve.all, seconds, near);
        attacks[i % 4] += peak.height;
        bass[i % 4] += bassNear (curve, peak.seconds);
    });

    // Every other beat of the fast count is louder. If those are snares, the kicks are on the others. If there
    // are kicks among them, they are all the beats there are, with hats between.
    const auto loud = attacks[0] + attacks[2] > attacks[1] + attacks[3] ? 0u : 1u, soft = 1 - loud;
    const bool countsFast = std::max (bass[loud], bass[loud + 2]) < std::max (bass[soft], bass[soft + 2]);
    return countsFast == isFast ? 1 : countsFast ? 2 : 0.5;
}
}
