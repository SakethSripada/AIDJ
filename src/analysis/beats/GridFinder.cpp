#include "GridFinder.h"
#include "analysis/beats/Bars.h"
#include "analysis/beats/BeatNumbers.h"
#include "dsp/analysis/BeatTracker.h"
#include <algorithm>
#include <cmath>

namespace aidj::analysis
{
namespace
{
constexpr double slowest = 78;                  // BPM; anything slower is counted twice as fast, as DJs do

struct Pulse
{
    std::vector<HeardBeat> beats;               // numbered
    double lag = 0;
    std::vector<double> downbeats;              // seconds, only without the model
};

Pulse pulseFrom (const GridInput& input)
{
    Pulse pulse;

    if (input.odds != nullptr)
    {
        auto peaks = peaksOf (input.odds->beat);
        if (peaks.size() < 16) peaks = peaksOf (input.odds->beat, -2);
        pulse.beats = numberBeats (peaks);
        pulse.lag = BeatModel::lag;
        return pulse;
    }

    const auto found = dsp::trackBeats (input.sound, dsp::analyzeRhythm (input.sound));
    for (std::size_t i = 0; i < found.beats.size(); ++i)
    {
        pulse.beats.push_back ({ (double) i, found.beats[i], 1 });
        if ((int) i % 4 == found.firstDownbeat % 4) pulse.downbeats.push_back (found.beats[i]);
    }

    return pulse;
}

/** The whole beats of a path that are heard, as a first beat and the times from there on. */
struct Beats { double first = 0; std::vector<double> seconds; };

Beats beatsOf (const BeatGrid& grid, double from, double to)
{
    Beats beats { std::ceil (grid.beatAt (from) - 0.25), {} };
    for (double beat = beats.first; grid.secondsAt (beat) < to; ++beat) beats.seconds.push_back (grid.secondsAt (beat));
    return beats;
}

/** How much a downbeat was heard at each beat. */
std::vector<double> evidenceOf (const std::vector<double>& downbeats, const std::vector<double>& beats)
{
    std::vector<double> result;
    for (double beat : beats)
    {
        const auto next = std::lower_bound (downbeats.begin(), downbeats.end(), beat - 0.05);
        result.push_back (next != downbeats.end() && *next < beat + 0.05 ? 1.0 : 0.0);
    }
    return result;
}
}

GridEstimate findGrid (const GridInput& input)
{
    const auto pulse = pulseFrom (input);
    const auto path = findTempoPath (input.onsets, pulse.beats, pulse.lag);
    if (! path) return {};

    GridEstimate result { BeatGrid::fromAnchors (path->anchors), path->kind, 0, 0, path->jitter, path->clarity };
    if (! result.grid.isValid()) return {};
    if (result.grid.bpm() < slowest) result.grid = result.grid.scaled (2);

    const auto beats = beatsOf (result.grid, input.audibleStart, input.audibleEnd);
    const auto bars = input.odds != nullptr ? findBars (input.odds->downbeat, MelSpectrogram::framesPerSecond, beats.seconds)
                                            : findBars (evidenceOf (pulse.downbeats, beats.seconds));
    result.barConfidence = bars.confidence;

    // The first bar that is heard: one that starts up to a beat before the sound does counts.
    double downbeat = beats.first + bars.first;
    while (result.grid.secondsAt (downbeat - bars.beatsPerBar + 1) >= input.audibleStart - 0.02) downbeat -= bars.beatsPerBar;
    while (result.grid.secondsAt (downbeat + 1) < input.audibleStart - 0.02) downbeat += bars.beatsPerBar;

    if (path->kind == TempoPath::Kind::steady)
        result.grid = BeatGrid::steady (result.grid.secondsAt (downbeat), result.grid.bpm());
    else
        result.grid = result.grid.withDownbeatMoved ((int) std::lround (downbeat));

    result.grid.beatsPerBar = bars.beatsPerBar;
    result.confidence = 0.5f;
    return result;
}
}
