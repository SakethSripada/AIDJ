#include "SteadyGrid.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>

namespace spritz::analysis
{
namespace
{
constexpr double rate = OnsetCurve::rate;

float quantile (std::vector<float> values, double part)
{
    if (values.empty()) return 0;
    const auto place = values.begin() + (std::ptrdiff_t) (part * (double) (values.size() - 1));
    std::nth_element (values.begin(), place, values.end());
    return *place;
}

double median (std::vector<double> values)
{
    if (values.empty()) return 0;
    const auto place = values.begin() + (std::ptrdiff_t) (values.size() / 2);
    std::nth_element (values.begin(), place, values.end());
    return *place;
}

/** The attacks, those of kicks twice, without the few that tower above all others. They are made wide
    enough that a search in steps of a millisecond doesn't step over them. */
std::vector<float> softened (const OnsetCurve& onsets)
{
    auto curve = onsets.all;
    for (std::size_t i = 0; i < curve.size(); ++i) curve[i] *= 1.0f + onsets.kicks[i];
    constexpr int reach = 24;
    constexpr double width = 8;
    std::array<float, 2 * reach + 1> bell;
    float sum = 0;
    for (int i = -reach; i <= reach; ++i) sum += bell[(std::size_t) (i + reach)] = (float) std::exp (-0.5 * i * i / (width * width));
    for (auto& b : bell) b /= sum;

    std::vector<float> audible;
    std::copy_if (curve.begin(), curve.end(), std::back_inserter (audible), [] (float x) { return x > 0; });
    const float ceiling = quantile (std::move (audible), 0.995);

    std::vector<float> limited (curve.size() + 2 * reach), result (curve.size());
    std::transform (curve.begin(), curve.end(), limited.begin() + reach, [ceiling] (float x) { return std::min (x, ceiling); });
    for (std::size_t i = 0; i < result.size(); ++i)
        for (std::size_t k = 0; k < bell.size(); ++k) result[i] += bell[k] * limited[i + k];

    return result;
}

/** Tries every tempo and phase near a line and returns the one with the most attack on its beats. */
BeatLine combNear (const std::vector<float>& attacks, const BeatLine& line, double firstBeat, int count, double lag)
{
    constexpr double reach = 0.07, step = 0.001, belief = 0.035;        // seconds; people and models tap early or late
    const double middle = firstBeat + (count - 1) / 2.0, center = line.at (middle), widest = 0.05 / count;
    const double periodStep = 0.0015 / std::max (count / 2.0, 1.0);
    const auto last = (std::int64_t) attacks.size() - 1;
    BeatLine best = line;
    double bestScore = -1;

    for (double change = -widest; change <= widest; change += periodStep)
        for (double offset = -lag - reach; offset < -lag + reach; offset += step)
        {
            const double period = line.period + change, first = center + offset - period * (count - 1) / 2.0;
            double sum = 0;
            for (int i = 0; i < count; ++i) sum += attacks[(std::size_t) std::clamp<std::int64_t> (std::llround ((first + i * period) * rate), 0, last)];

            const double surprise = (offset + lag) / belief, score = sum * std::exp (-0.5 * surprise * surprise);
            if (score > bestScore) { bestScore = score; best = { center + offset - period * middle, period }; }
        }

    return best;
}

/** Blocks in which the attacks are clear but elsewhere mean that the tempo isn't constant. */
bool holdsEverywhere (const std::vector<float>& curve, const BeatLine& line, double firstBeat, int count, int blockBeats, double tolerance)
{
    constexpr double clear = 5, reach = 0.045, slip = 0.03;
    int blocks = 0, bad = 0;
    bool runs = false, wasBad = false, allLate = true, allEarly = true;
    double farthest = 0;

    for (int from = 0; from < std::max (count - blockBeats / 2, 1); from += blockBeats)
    {
        const auto fold = foldAt (curve, line, firstBeat + from, std::min (blockBeats, count - from), reach);
        const bool isClear = fold.clarity > clear, isBad = isClear && std::abs (fold.offset) > tolerance;
        blocks += isClear;
        bad += isBad;
        runs = runs || (isBad && wasBad);
        wasBad = isBad;
        if (! isBad) continue;
        (fold.offset > 0 ? allEarly : allLate) = false;
        farthest = std::max (farthest, std::abs (fold.offset));
    }

    if (blocks < 2) return true;
    const bool drifts = runs && bad > 2 && (allLate || allEarly) && farthest < slip;
    return bad <= 0.2 * blocks && ! drifts;
}

/** The attacks one by one, and the line through them. */
SteadyGrid measured (const OnsetCurve& curve, BeatLine line, double firstBeat, double lastBeat)
{
    const int count = (int) std::lround (lastBeat - firstBeat) + 1;
    std::vector<HeardBeat> attacks;
    std::vector<float> heights;

    for (int i = 0; i < count; ++i)
    {
        const auto peak = OnsetCurve::peakNear (curve.all, line.at (firstBeat + i), 0.008);
        attacks.push_back ({ firstBeat + i, peak.seconds, peak.height });
        heights.push_back (peak.height);
    }

    const float enough = 0.3f * quantile (std::move (heights), 0.9);
    std::erase_if (attacks, [enough] (const HeardBeat& a) { return a.weight <= enough; });
    if (attacks.size() >= 16) line = fitLine (attacks, line, 0.004, 0.0012);

    std::vector<double> misses;
    for (auto& a : attacks) misses.push_back (a.seconds - line.at (a.number));
    const double usual = median (misses);
    for (auto& m : misses) m = std::abs (m - usual);

    SteadyGrid grid { line, firstBeat, lastBeat };
    grid.jitter = 1.4826 * median (std::move (misses));
    const double periodError = std::max (grid.jitter, 2.0e-5) * std::sqrt (12.0 / (double) std::max<std::size_t> (attacks.size(), 1)) / count;
    grid.tempoError = periodError / line.period * line.bpm();
    grid.clarity = foldAt (curve.all, line, firstBeat, count, 0.045).clarity;
    return grid;
}
}

Fold foldAt (const std::vector<float>& curve, const BeatLine& line, double firstBeat, int count, double reach)
{
    std::vector<double> seconds;
    for (int i = 0; i < count; ++i) seconds.push_back (line.at (firstBeat + i));
    return foldAt (curve, seconds, reach);
}

BeatLine placedOnKicks (const OnsetCurve& curve, BeatLine line, double firstBeat, double lastBeat)
{
    constexpr double near = 0.004, trusted = 0.003;
    std::vector<double> beats, kicks;
    std::vector<float> heights;

    for (double beat = firstBeat; beat <= lastBeat; ++beat)
    {
        beats.push_back (line.at (beat));
        heights.push_back (OnsetCurve::peakNear (curve.kicks, beats.back(), near).height);
    }

    const float enough = 0.5f * quantile (heights, 0.9);
    for (std::size_t i = 0; i < beats.size(); ++i) if (heights[i] > enough) kicks.push_back (beats[i]);

    // Hats are often a little early and claps a little late, so they only decide where kicks are rare or
    // can't be told from a bass that is played by hand.
    const auto fromKicks = foldAt (curve.all, kicks, near);
    const bool areKicksClear = kicks.size() >= 16 && std::abs (fromKicks.offset) < trusted;
    line.start += areKicksClear ? fromKicks.offset : foldAt (curve.all, beats, near).offset;
    return line;
}

Fold foldAt (const std::vector<float>& curve, std::span<const double> times, double reach)
{
    constexpr double belief = 0.015;            // seconds; nearer attacks are likelier to be the beat
    const auto width = (std::int64_t) std::llround (reach * rate);
    const auto size = (std::size_t) (2 * width + 1);
    std::vector<std::vector<float>> beats;
    std::vector<float> heights;

    for (double seconds : times)
    {
        const double center = seconds * rate;
        const auto whole = (std::int64_t) std::floor (center);
        const auto part = (float) (center - (double) whole);
        if (whole - width < 0 || whole + width + 1 >= (std::int64_t) curve.size()) continue;

        std::vector<float> around (size);
        const float* c = curve.data() + whole - width;
        for (std::size_t k = 0; k < size; ++k) around[k] = c[k] + part * (c[k + 1] - c[k]);
        heights.push_back (*std::max_element (around.begin(), around.end()));
        beats.push_back (std::move (around));
    }

    if (beats.empty()) return {};

    // One crash must not outvote many kicks.
    const float ceiling = quantile (heights, 0.75) + 1.0e-9f;
    std::vector<double> mean (size);
    for (auto& beat : beats)
        for (std::size_t k = 0; k < size; ++k) mean[k] += std::min (beat[k], ceiling) / (double) beats.size();

    std::size_t best = 1;
    double bestScore = -1;
    for (std::size_t k = 1; k + 1 < size; ++k)
    {
        const double away = ((double) k - (double) width) / rate / belief, score = mean[k] * std::exp (-0.5 * away * away);
        if (score > bestScore) { bestScore = score; best = k; }
    }

    const double a = mean[best - 1], b = mean[best], c = mean[best + 1], bend = a - 2 * b + c;
    const double between = bend < 0 ? std::clamp (0.5 * (a - c) / bend, -0.5, 0.5) : 0.0;
    return { ((double) best - (double) width + between) / rate, b / (median (mean) + 1.0e-9) };
}

std::optional<SteadyGrid> fitSteadyGrid (const OnsetCurve& curve, std::span<const HeardBeat> beats, const SteadyOptions& options)
{
    if (beats.size() < 8 || curve.all.empty()) return {};

    // The beats as heard have to be near a line at all.
    auto line = fitLine (beats, fitLine (beats), 0.05, 0.03);
    constexpr std::size_t smoothing = 8;
    for (std::size_t i = smoothing; i + smoothing < beats.size(); ++i)
    {
        std::vector<double> away;
        for (auto k = i - smoothing; k <= i + smoothing; ++k) away.push_back (beats[k].seconds - line.at (beats[k].number));
        if (std::abs (median (std::move (away))) > 0.045) return {};
    }

    const double firstBeat = beats.front().number, lastBeat = beats.back().number;
    const int count = (int) std::lround (lastBeat - firstBeat) + 1;
    line = combNear (softened (curve), line, firstBeat, count, options.lag);
    auto grid = measured (curve, line, firstBeat, lastBeat);
    if (! holdsEverywhere (curve.all, grid.line, firstBeat, count, options.blockBeats, options.tolerance)) return {};
    // Where hands slow down and speed up again within a block, the attacks of the whole block are a blur.
    constexpr double byHand = 0.01;
    if (! holdsEverywhere (curve.all, grid.line, firstBeat, count, options.blockBeats / 4, byHand)) return {};
    return grid;
}

SteadyGrid extended (const OnsetCurve& curve, SteadyGrid grid, double from, double to)
{
    constexpr int block = 16;
    constexpr double clear = 4, reach = 0.045, tolerance = 0.003, hopeless = -3;

    // Returns how many beats further it goes. Blocks that agree speak for it, blocks that disagree against
    // it, and it ends where the most has spoken for it.
    const auto follow = [&] (double beat, int direction)
    {
        double balance = 0, best = 0;
        int farthest = 0;

        for (int n = 0;; n += block)
        {
            const double first = direction > 0 ? beat + 1 + n : beat - n - block;
            if (grid.line.at (first) < from - 0.05 || grid.line.at (first + block - 1) > to + 0.05) break;
            const auto fold = foldAt (curve.all, grid.line, first, block, reach);
            if (fold.clarity > clear) balance += std::abs (fold.offset) < tolerance ? 1 : -1;
            if (balance > best) { best = balance; farthest = n + block; }
            if (balance < best + hopeless) break;
        }

        return farthest;
    };

    // The longer it gets, the better its tempo is known, and the farther it can be followed.
    for (int round = 0; round < 6; ++round)
    {
        const int before = follow (grid.firstBeat, -1), after = follow (grid.lastBeat, 1);
        if (before + after == 0) break;
        grid = measured (curve, grid.line, grid.firstBeat - before, grid.lastBeat + after);
    }

    return grid;
}
}
