#include "GridFinder.h"
#include "analysis/beats/Bars.h"
#include "analysis/beats/Changes.h"
#include "analysis/beats/Rhythm.h"
#include "dsp/analysis/BeatTracker.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace spritz::analysis
{
namespace
{
constexpr double slowest = 78;                  // BPM; anything slower is counted twice as fast, as DJs do

struct Pulse
{
    std::vector<HeardBeat> beats;
    double lag = 0;
};

Pulse pulseFrom (const GridInput& input)
{
    Pulse pulse;

    if (input.odds != nullptr)
    {
        auto peaks = peaksOf (input.odds->beat);
        if (peaks.size() < 16) peaks = peaksOf (input.odds->beat, -2);
        pulse.beats = std::move (peaks);
        pulse.lag = BeatModel::lag;
        return pulse;
    }

    const auto found = dsp::trackBeats (input.sound, dsp::analyzeRhythm (input.sound));
    for (double seconds : found.beats) pulse.beats.push_back ({ 0, seconds, 1 });
    return pulse;
}

/** The grid with its beat 0 where beat `beats` was. */
BeatGrid shiftedByBeats (const BeatGrid& grid, double beats)
{
    std::vector<BeatGrid::Anchor> anchors (grid.points().begin(), grid.points().end());
    for (auto& a : anchors) a.beat -= beats;
    return BeatGrid::fromAnchors (std::move (anchors));
}

/** The whole beats of a path that are heard, as a first beat and the times from there on. */
struct Beats { double first = 0; std::vector<double> seconds; };

Beats beatsOf (const BeatGrid& grid, double from, double to)
{
    Beats beats { std::ceil (grid.beatAt (from) - 0.25), {} };
    for (double beat = beats.first; grid.secondsAt (beat) < to; ++beat) beats.seconds.push_back (grid.secondsAt (beat));
    return beats;
}

/** How much each beat sounds like the first of a bar. */
std::vector<double> downbeatEvidence (const GridInput& input, const std::vector<double>& beats)
{
    return input.odds != nullptr ? evidenceAt (input.odds->downbeat, MelSpectrogram::framesPerSecond, beats) : changesAt (input.bands, beats);
}

/** Whether bars start at every eighth beat rather than at every fourth. */
bool areBarsTwiceAsLong (std::span<const double> evidence)
{
    std::array<double, 8> sums {}, counts {};
    for (std::size_t i = 0; i < evidence.size(); ++i) { sums[i % 8] += evidence[i]; ++counts[i % 8]; }
    if (evidence.size() < 32) return false;
    for (std::size_t i = 0; i < 8; ++i) sums[i] /= counts[i];

    const auto best = (std::size_t) (std::max_element (sums.begin(), sums.end()) - sums.begin());
    return sums[best] > 0 && sums[(best + 4) % 8] < -1.5;
}

/** Twice or half as many beats, if that is how people would count them. */
BeatGrid countedAsPeopleDo (const GridInput& input, BeatGrid grid)
{
    if (input.odds == nullptr)
    {
        grid = grid.scaled (countingFromSnares (input.onsets, grid, input.audibleStart, input.audibleEnd));
        // Only where one place in the beat is the same all along.
        if (grid.isSteady()) grid = shiftedByBeats (grid, offsetToAttacks (input.onsets, grid, input.audibleStart, input.audibleEnd));
    }
    else if (grid.bpm() >= 2 * slowest && areBarsTwiceAsLong (downbeatEvidence (input, beatsOf (grid, input.audibleStart, input.audibleEnd).seconds)))
    {
        grid = grid.scaled (0.5);
        // Of the two ways to leave out every other beat, the one that keeps the beats that are heard.
        const auto sum = [&] (const BeatGrid& g)
        {
            const auto heard = evidenceAt (input.odds->beat, MelSpectrogram::framesPerSecond, beatsOf (g, input.audibleStart, input.audibleEnd).seconds);
            return std::accumulate (heard.begin(), heard.end(), 0.0);
        };
        if (const auto other = shiftedByBeats (grid, 0.5); sum (other) > sum (grid)) grid = other;
    }

    return grid.bpm() < slowest ? grid.scaled (2) : grid;
}

/** How many of the beats that were heard are on the grid or halfway between two of its beats. */
double agreementOf (const Pulse& pulse, const BeatGrid& grid)
{
    constexpr double near = 0.035;
    double agreeing = 0;
    for (auto& b : pulse.beats)
    {
        const double seconds = b.seconds - pulse.lag, place = std::round (grid.beatAt (seconds) * 2) / 2;
        if (std::abs (grid.secondsAt (place) - seconds) < near) ++agreeing;
    }
    return agreeing / (double) std::max<std::size_t> (pulse.beats.size(), 1);
}

/** Attacks that stand out and beats that agree speak for a grid, and bars that can't be told from their
    neighbors against it, as mixes are lined up by bars. Hands that vary leave flams in a long blend. */
float confidenceIn (const GridEstimate& grid, double agreement, bool hasModel)
{
    const double clear = std::clamp ((grid.clarity - 1) / 3, 0.0, 1.0);
    // The tracker without the model looks for one tempo, and finds others only by chance.
    const double tight = grid.kind == TempoPath::Kind::played ? std::clamp (1.1 - grid.jitter / 0.012, 0.3, 0.8)
                       : grid.kind == TempoPath::Kind::stepped && ! hasModel ? 0.65 : 1.0;
    const double bars = 0.75 + 0.25 * std::min (1.0, 2.0 * grid.barConfidence);
    return (float) ((0.3 + 0.3 * clear + 0.4 * agreement) * tight * bars * (hasModel ? 1.0 : 0.85));
}
}

GridEstimate findGrid (const GridInput& input)
{
    const auto pulse = pulseFrom (input);
    const auto path = findTempoPath (input.onsets, pulse.beats, pulse.lag);
    if (! path) return {};

    GridEstimate result { BeatGrid::fromAnchors (path->anchors), path->kind, 0, 0, path->jitter, path->clarity };
    if (! result.grid.isValid()) return {};
    result.grid = countedAsPeopleDo (input, result.grid);

    const auto beats = beatsOf (result.grid, input.audibleStart, input.audibleEnd);
    const auto evidence = downbeatEvidence (input, beats.seconds);
    const auto bars = findBars (evidence, input.odds != nullptr);
    result.barConfidence = bars.confidence;

    double downbeat = beats.first + bars.first;
    while (result.grid.secondsAt (downbeat - bars.beatsPerBar + 1) >= input.audibleStart - 0.02) downbeat -= bars.beatsPerBar;
    while (result.grid.secondsAt (downbeat + 1) < input.audibleStart - 0.02) downbeat += bars.beatsPerBar;

    if (path->kind == TempoPath::Kind::steady)
        result.grid = BeatGrid::steady (result.grid.secondsAt (downbeat), result.grid.bpm());
    else
        result.grid = shiftedByBeats (result.grid, downbeat);

    result.grid.beatsPerBar = bars.beatsPerBar;
    result.confidence = confidenceIn (result, agreementOf (pulse, result.grid), input.odds != nullptr);
    return result;
}
}
