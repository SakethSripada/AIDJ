#include "TempoPath.h"
#include "analysis/beats/BeatNumbers.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

namespace spritz::analysis
{
namespace
{
/** Where to cut the beats so that each part has a constant tempo: the cheapest way, when missing a beat
    by 12 ms costs 1 and every part 40. Returns the first index of each part, and the end. */
std::vector<std::size_t> cutByTempo (std::span<const HeardBeat> beats)
{
    constexpr double off = 0.012, partCost = 40;
    constexpr std::size_t shortest = 16;
    const auto count = beats.size();

    struct Sums { double w = 0, x = 0, y = 0, xx = 0, xy = 0, yy = 0; };
    std::vector<Sums> sums (count + 1);

    for (std::size_t i = 0; i < count; ++i)
    {
        const double w = std::clamp (beats[i].weight, 0.05, 1.0), x = beats[i].number, y = beats[i].seconds - beats[0].seconds;
        const auto& s = sums[i];
        sums[i + 1] = { s.w + w, s.x + w * x, s.y + w * y, s.xx + w * x * x, s.xy + w * x * y, s.yy + w * y * y };
    }

    const auto missed = [&] (std::size_t from, std::size_t to)
    {
        const auto &a = sums[from], &b = sums[to];
        const double w = b.w - a.w, x = b.x - a.x, y = b.y - a.y;
        const double xx = b.xx - a.xx - x * x / w, xy = b.xy - a.xy - x * y / w, yy = b.yy - a.yy - y * y / w;
        return std::max (0.0, yy - xy * xy / std::max (xx, 1.0e-9)) / (off * off);
    };

    std::vector<double> cost (count + 1, std::numeric_limits<double>::infinity());
    std::vector<std::size_t> before (count + 1);
    cost[0] = 0;

    for (std::size_t to = std::min (shortest, count); to <= count; ++to)
        for (std::size_t from = 0; from == 0 || from + shortest <= to; ++from)
            if (const double c = cost[from] + missed (from, to) + partCost; c < cost[to]) { cost[to] = c; before[to] = from; }

    std::vector<std::size_t> cuts { count };
    while (cuts.back() > 0) cuts.push_back (before[cuts.back()]);
    std::reverse (cuts.begin(), cuts.end());
    return cuts;
}

struct Part
{
    double first = 0, last = 0;                         // beats
    SteadyGrid grid;
    BeatLine line;                                      // of the grid, at a round tempo if possible
};

/** The parts that one line explains, as long as possible. Each is numbered by itself. */
std::vector<Part> findParts (const OnsetCurve& curve, std::span<const HeardBeat> beats, double lag)
{
    constexpr double shortest = 48;                     // beats; fewer say too little about a tempo
    if (beats.size() < 16) return {};
    const auto cuts = cutByTempo (beats);
    std::optional<SteadyGrid> longest;

    for (std::size_t i = 0; i + 1 < cuts.size(); ++i)
    {
        const auto some = beats.subspan (cuts[i], cuts[i + 1] - cuts[i]);
        const double length = some.back().number - some.front().number;
        if (length < shortest || (longest && length <= longest->lastBeat - longest->firstBeat)) continue;
        if (const auto grid = fitSteadyGrid (curve, some, { .lag = lag, .blockBeats = 16, .tolerance = 0.0025 })) longest = grid;
    }

    if (! longest) return {};
    const auto grid = extended (curve, *longest, beats.front().seconds, beats.back().seconds);
    const Part part { grid.firstBeat, grid.lastBeat, grid, placedOnKicks (curve, snapTempo (curve, grid), grid.firstBeat, grid.lastBeat) };

    const auto isBefore = [] (const HeardBeat& b, double seconds) { return b.seconds < seconds; };
    const auto begins = std::lower_bound (beats.begin(), beats.end(), part.line.at (part.first - 0.5), isBefore);
    const auto ends = std::lower_bound (begins, beats.end(), part.line.at (part.last + 0.5), isBefore);

    auto result = findParts (curve, std::span (beats.begin(), begins), lag);
    result.push_back (part);
    for (auto& later : findParts (curve, std::span (ends, beats.end()), lag)) result.push_back (later);
    return result;
}

/** The times of beats that no click gave: each from a line through its neighbors, which evens out what
    a hand is off by but follows the band. */
class PlayedBeats
{
public:
    PlayedBeats (const OnsetCurve& curve, std::span<const HeardBeat> beats, double lag)
    {
        std::vector<float> heights;
        std::vector<OnsetCurve::Peak> peaks;

        for (auto& b : beats)
        {
            peaks.push_back (OnsetCurve::peakNear (curve.all, b.seconds - lag, 0.022));
            heights.push_back (peaks.back().height);
        }

        auto sorted = heights;
        std::sort (sorted.begin(), sorted.end());
        const float usual = sorted[(std::size_t) (0.6 * (double) (sorted.size() - 1))] + 1.0e-9f;

        double mean = 1.0e-9;
        for (float x : curve.all) mean += x / (double) curve.all.size();
        height = usual / mean;

        for (std::size_t i = 0; i < beats.size(); ++i)
        {
            const bool isAttack = heights[i] > 0.35f * usual;
            const double trust = std::clamp (beats[i].weight, 0.05, 1.0) * std::clamp (heights[i] / usual, 0.1f, 1.0f);
            attacks.push_back ({ beats[i].number, isAttack ? peaks[i].seconds : beats[i].seconds - lag, trust });
        }

        // Lines cut the corners where a tempo bends. What they leave there is found the same way and added
        // (Tukey's twicing), on top of a second for each beat, as lines of beats have to go up.
        for (auto& a : attacks) corners.push_back ({ a.number, a.number + a.seconds - near (attacks, a.number), a.weight });
    }

    double at (double beat) const                       { return near (attacks, beat) + near (corners, beat) - beat; }

    /** How far single attacks are from where at() puts them, typically. */
    double jitter() const
    {
        std::vector<double> away;
        for (auto& a : attacks) away.push_back (std::abs (a.seconds - at (a.number)));
        const auto middle = away.begin() + (std::ptrdiff_t) (away.size() / 2);
        std::nth_element (away.begin(), middle, away.end());
        return 1.4826 * *middle;
    }

    /** How many times an attack is higher than what is between them, typically. */
    double clarity() const                              { return height; }

private:
    /** At a beat, the line through what was heard in the bar before it and the bar after it. */
    static double near (const std::vector<HeardBeat>& attacks, double beat)
    {
        constexpr double reach = 4;
        const auto isBefore = [] (const HeardBeat& a, double number) { return a.number < number; };
        auto from = std::lower_bound (attacks.begin(), attacks.end(), beat - reach, isBefore);
        auto to = std::lower_bound (from, attacks.end(), beat + reach + 0.5, isBefore);

        // At the ends and in gaps, what is nearest.
        while (to - from < 5 && (from != attacks.begin() || to != attacks.end()))
        {
            if (from != attacks.begin()) --from;
            if (to != attacks.end()) ++to;
        }

        const std::span<const HeardBeat> around (from, to);
        return fitLine (around, fitLine (around), 0.02, 0.01).at (beat);
    }

    std::vector<HeardBeat> attacks, corners;
    double height = 0;
};

/** Leaves out the anchors that the others already say within `tolerance` seconds. */
void addSimplified (std::span<const BeatGrid::Anchor> points, double tolerance, std::vector<BeatGrid::Anchor>& result)
{
    if (points.empty()) return;
    const auto &a = points.front(), &b = points.back();
    std::size_t worst = 0;
    double farthest = tolerance;

    for (std::size_t i = 1; i + 1 < points.size(); ++i)
    {
        const double expected = a.seconds + (points[i].beat - a.beat) * (b.seconds - a.seconds) / (b.beat - a.beat);
        if (const double away = std::abs (points[i].seconds - expected); away > farthest) { farthest = away; worst = i; }
    }

    if (worst == 0) { result.push_back (b); return; }
    addSimplified (points.first (worst + 1), tolerance, result);
    addSimplified (points.subspan (worst), tolerance, result);
}

/** The beat on which the tempo changes between two steady parts. Both lines have a beat there. */
struct Seam
{
    double before = 0, after = 0;                       // its number on each line
    bool isClean = false;                               // otherwise there is something between that fits neither
};

Seam seamBetween (const Part& a, const Part& b)
{
    // It lies between the parts, but attacks of the one may fall on the line of the other for a while.
    constexpr double slack = 16, close = 0.004;
    const double from = std::min (a.line.at (a.last), b.line.at (b.first)) - slack * a.line.period;
    const double to = std::max (a.line.at (a.last), b.line.at (b.first)) + slack * a.line.period;
    const double middle = (a.line.at (a.last) + b.line.at (b.first)) / 2;
    Seam best { a.last, b.first, false };
    double bestCost = 1;

    for (double beat = std::ceil ((from - a.line.start) / a.line.period); a.line.at (beat) <= to; ++beat)
    {
        const double seconds = a.line.at (beat), other = std::round ((seconds - b.line.start) / b.line.period);
        const double away = std::abs (b.line.at (other) - seconds);
        const double cost = away / close + 0.02 * std::abs (seconds - middle) / a.line.period;
        if (away < close && cost < bestCost) { bestCost = cost; best = { beat, other, true }; }
    }

    return best;
}

TempoPath steadyPath (const OnsetCurve& curve, const SteadyGrid& grid)
{
    const auto line = placedOnKicks (curve, snapTempo (curve, grid), grid.firstBeat, grid.lastBeat);
    const double middle = std::floor ((grid.firstBeat + grid.lastBeat) / 2);
    TempoPath path { TempoPath::Kind::steady, {}, grid.jitter, grid.clarity };
    for (double beat : { middle - 512, middle + 512 }) path.anchors.push_back ({ beat, line.at (beat) });
    return path;
}

TempoPath steppedPath (std::span<const Part> parts)
{
    TempoPath path { TempoPath::Kind::stepped, { { parts.front().first, parts.front().line.at (parts.front().first) } }, 0, 0 };
    double added = 0, beats = 0;                        // from the numbers of a part to those of the path

    for (std::size_t i = 0; i < parts.size(); ++i)
    {
        const auto& part = parts[i];
        const double length = part.last - part.first + 1;
        beats += length;
        path.jitter += length * part.grid.jitter;
        path.clarity += length * part.grid.clarity;

        if (i + 1 == parts.size())
        {
            path.anchors.push_back ({ part.last + added, part.line.at (part.last) });
            break;
        }

        const auto& next = parts[i + 1];
        const auto seam = seamBetween (part, next);
        path.anchors.push_back ({ seam.before + added, part.line.at (seam.before) });
        added += seam.before - seam.after;

        if (! seam.isClean)
        {
            const double gap = next.line.at (seam.after) - part.line.at (seam.before);
            added += std::max (1.0, std::round (gap / part.line.period));
            path.anchors.push_back ({ seam.after + added, next.line.at (seam.after) });
        }
    }

    path.jitter /= beats;
    path.clarity /= beats;
    return path;
}

TempoPath playedPath (const OnsetCurve& curve, std::span<const HeardBeat> beats, double lag)
{
    constexpr double beatsPerPoint = 4, tolerance = 0.0015;
    const PlayedBeats played (curve, beats, lag);
    std::vector<BeatGrid::Anchor> points;

    const auto add = [&] (double beat)
    {
        const double seconds = played.at (beat);
        if (points.empty() || (beat > points.back().beat && seconds > points.back().seconds)) points.push_back ({ beat, seconds });
    };

    for (double beat = beats.front().number; beat < beats.back().number; beat += beatsPerPoint) add (beat);
    add (beats.back().number);

    TempoPath path { TempoPath::Kind::played, { points.front() }, played.jitter(), played.clarity() };
    if (points.size() > 1) addSimplified (points, tolerance, path.anchors);
    return path;
}
}

BeatLine snapTempo (const OnsetCurve& curve, const SteadyGrid& grid)
{
    const double beats = grid.lastBeat - grid.firstBeat, middle = (grid.firstBeat + grid.lastBeat) / 2, bpm = grid.line.bpm();
    const auto height = [&] (const BeatLine& line)
    {
        // The attacks that it hits, give or take 3 ms, without letting a few crashes decide.
        std::vector<float> heights;
        for (double beat = grid.firstBeat; beat <= grid.lastBeat; ++beat) heights.push_back (OnsetCurve::peakNear (curve.all, line.at (beat), 0.003).height);
        std::sort (heights.begin(), heights.end());
        const float ceiling = heights[heights.size() * 3 / 4];
        return std::accumulate (heights.begin(), heights.end(), 0.0, [ceiling] (double sum, float h) { return sum + std::min (h, ceiling); });
    };

    const double measured = height (grid.line);
    const double open = std::max (0.0006, 4 * grid.tempoError / bpm * grid.line.period * beats / 2);

    for (double unit : { 1.0, 0.5, 0.1, 0.05, 0.01 })
    {
        const double period = 60.0 / (std::round (bpm / unit) * unit), moved = std::abs (period - grid.line.period) * beats / 2;
        const BeatLine round { grid.line.at (middle) - period * middle, period };

        // Either the ends move by no more than the measurement leaves open, or it is a tempo that people
        // choose and the attacks are as close to it. Without drums they are too soft to measure well.
        if (moved < open || (unit >= 0.5 && moved < 0.015 && height (round) > 0.97 * measured)) return round;
    }

    return grid.line;
}

std::optional<TempoPath> findTempoPath (const OnsetCurve& curve, std::span<const HeardBeat> heard, double lag)
{
    const auto beats = numberBeats (heard);
    if (beats.size() < 8 || curve.all.empty()) return {};
    if (const auto grid = fitSteadyGrid (curve, beats, { .lag = lag })) return steadyPath (curve, *grid);

    // Counting from beat to beat fails where many are missing or added. If one line has nearly all of them,
    // that doesn't matter.
    constexpr double nearlyAll = 0.8, most = 0.55, tight = 0.7;
    const auto common = findCommonLine (heard);
    const auto commonGrid = [&]() -> std::optional<SteadyGrid>
    {
        return common.beats.size() < 32 || common.tightness < tight ? std::nullopt : fitSteadyGrid (curve, common.beats, { .lag = lag });
    };

    if (common.share > nearlyAll || common.agreement > nearlyAll) if (const auto grid = commonGrid()) return steadyPath (curve, *grid);

    const auto parts = findParts (curve, beats, lag);
    double seconds = 0;
    for (auto& p : parts) seconds += p.line.at (p.last) - p.line.at (p.first);

    // What no part covers are breakdowns and noises, where the grid goes on unheard. But if that is most of
    // the track, it is a band that kept its tempo for a while.
    if (seconds > 0.5 * (beats.back().seconds - beats.front().seconds))
        return parts.size() == 1 ? steadyPath (curve, parts.front().grid) : steppedPath (parts);

    if (common.share > most) if (const auto grid = commonGrid()) return steadyPath (curve, *grid);
    return playedPath (curve, beats, lag);
}
}
