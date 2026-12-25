#include "plan/compile/Tape.h"
#include "plan/Notation.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace spritz::plan
{
namespace
{
using Point = Timeline::Place::Point;

constexpr double tiny = 1.0e-7;
constexpr double platterStep = 1.0 / 32;        // beats: about 700 frames, much less than a brake changes in

/** Speeds of the platter from a lane, which counts for the voice between `from` and `until`. Its first bar is at `origin`. */
void addRuns (std::vector<PlatterRun>& runs, const Voice& v, const std::vector<Lane>& lanes, double origin, double from, double until)
{
    const auto* lane = laneOf (lanes, "platter");
    if (lane == nullptr) return;
    until = std::min (until, v.end);

    const auto speedAt = [&] (double beat) { return (double) lane->curve.valueAt ((beat - origin) / 4, engine::ParamInfo::Unit::percent); };
    double at = from, position = 0;
    PlatterRun run;

    while (at < until - tiny)
    {
        const double next = std::min (until, at + platterStep);
        // At the start of a step a jump has happened, at its end the next one hasn't.
        const double before = speedAt (at), after = speedAt (next - tiny);

        if (std::abs (before - 1) > 1.0e-4 || std::abs (after - 1) > 1.0e-4)
        {
            if (run.points.empty()) { position = v.route.trackAt (at); run.start = at; run.points.push_back ({ at, position }); }
            position += 0.5 * (before + after) * (next - at) / v.ratio();
            run.points.push_back ({ next, position });
            run.end = next;
        }
        else if (! run.points.empty()) runs.push_back (std::exchange (run, {}));

        at = next;
    }

    if (! run.points.empty()) runs.push_back (std::move (run));
}

/** The way of the voice with what the lane "shift" does to it. The way itself stays as it is, since everything that
    is laid on the item is placed by it. */
std::vector<Route::Stretch> shiftedParts (const Voice& v)
{
    const auto parts = v.route.parts();
    std::vector<Route::Stretch> result (parts.begin(), parts.end());
    const double last = v.track->analysis->grid.beatAt (v.track->analysis->seconds);

    const auto shift = [&] (double from, double until, double beats)
    {
        if (beats == 0 || until <= from + tiny) return;
        std::vector<Route::Stretch> next;
        for (const auto& s : result)
        {
            const double a = std::max (from, s.set), b = std::min (until, s.setEnd());
            if (b <= a + tiny) { next.push_back (s); continue; }
            const auto piece = [&] (double start, double end, double by)
            {
                if (end > start + tiny) next.push_back ({ start, s.track + (start - s.set) / v.ratio() + by, end - start, by != 0 || s.isRound });
            };
            const double first = s.track + (a - s.set) / v.ratio() + beats / v.ratio();
            piece (s.set, a, 0);
            // Before the track and after it there is nothing to play.
            piece (a, b, first >= 0 && first + (b - a) / v.ratio() <= last ? beats / v.ratio() : 0);
            piece (b, s.setEnd(), 0);
        }
        result = std::move (next);
    };

    const auto apply = [&] (const std::vector<Lane>& lanes, double origin, double from, double until)
    {
        const auto* lane = laneOf (lanes, "shift");
        if (lane == nullptr) return;
        double at = origin, beats = lane->curve.first;
        for (const auto& s : lane->curve.steps)
        {
            const double next = origin + s.endBar * 4;
            shift (std::max (from, at), std::min (until, next), beats);
            at = next;
            beats = s.value;
        }
        shift (std::max (from, at), until, beats);
    };

    // As with the platter, a mix comes before the item.
    const double inEnd = std::min (v.inEnd(), v.outStart);
    const bool mixDecides = v.in != nullptr && laneOf (v.in->inLanes, "shift") != nullptr;
    if (mixDecides)         apply (v.in->inLanes, v.start, v.start, inEnd);
    apply (v.lanes(), v.start, mixDecides ? inEnd : v.start, v.outStart);
    if (v.out != nullptr)   apply (v.out->outLanes, v.outStart, v.outStart, v.end);
    return result;
}

/** Puts anchors and spans of tape together. */
class TapeWriter
{
public:
    TapeWriter (const BeatGrid& g, double sampleRate, double r) : grid (g), rate (sampleRate), ratio (r) {}

    void add (double set, double track, double length, bool isRound)
    {
        const double trackEnd = track + length / ratio;
        const double source = sourceAt (track), frames = sourceAt (trackEnd) - source;
        anchor (set, tapeEnd);

        for (const auto& a : grid.points())
            if (a.beat > track + tiny && a.beat < trackEnd - tiny)
                anchor (set + (a.beat - track) * ratio, tapeEnd + sourceAt (a.beat) - source);

        span (source, frames, isRound);
        tapeEnd += frames;
        anchor (set + length, tapeEnd);
    }

    std::vector<engine::TapeAnchor> anchors;
    std::vector<engine::TapeSpan> spans;

private:
    double sourceAt (double beat) const         { return grid.secondsAt (beat) * rate; }

    void anchor (double set, double tape)
    {
        if (! anchors.empty() && set <= anchors.back().setBeat + tiny) return;

        if (const auto n = anchors.size(); n >= 2)
        {
            // Points on a straight line say nothing, and a long loop would make thousands of them.
            const auto& a = anchors[n - 2];
            auto& b = anchors[n - 1];
            const double expected = a.tapeFrame + (tape - a.tapeFrame) * (b.setBeat - a.setBeat) / (set - a.setBeat);
            if (std::abs (expected - b.tapeFrame) < 1.0e-5) { b = { set, tape }; return; }
        }

        anchors.push_back ({ set, tape });
    }

    void span (double source, double frames, bool isRound)
    {
        if (! spans.empty())
        {
            auto& last = spans.back();
            const bool repeats = isRound && lastIsRound && std::abs (last.sourceStart - source) < 1.0e-3 && std::abs (last.length - frames) < 1.0e-3;
            const bool goesOn = ! isRound && ! lastIsRound && std::abs (last.sourceStart + last.length - source) < 1.0e-3;
            if (repeats)    { ++last.repeats; return; }
            if (goesOn)     { last.length += frames; return; }
        }

        // The crossfade has to fit into what is repeated.
        lastIsRound = isRound;
        spans.push_back ({ tapeEnd, source, frames, 1, (float) std::min (220.0, frames / 4) });
    }

    const BeatGrid& grid;
    double rate, ratio, tapeEnd = 0;
    bool lastIsRound = false;
};

engine::Segment platterSegment (const Voice& v, const PlatterRun& run, double sampleRate)
{
    const auto& grid = v.track->analysis->grid;
    engine::Segment s;
    s.pitch = engine::Pitch::vinyl;

    const auto [lowest, highest] = std::minmax_element (run.points.begin(), run.points.end(), [] (auto& a, auto& b) { return a.trackBeat < b.trackBeat; });
    // The tape has to go on a little on both sides of where the needle turns.
    const double first = grid.secondsAt (lowest->trackBeat - 1) * sampleRate, last = grid.secondsAt (highest->trackBeat + 1) * sampleRate;
    s.tape = { { 0, first, last - first, 1, 0 } };
    for (const auto& p : run.points) s.anchors.push_back ({ p.setBeat, grid.secondsAt (p.trackBeat) * sampleRate - first });
    return s;
}
}

std::uint64_t segmentId (int voice, int part, int version)
{
    return (std::uint64_t) (std::uint32_t) voice << 32 | (std::uint64_t) (std::uint16_t) part << 16 | (std::uint16_t) version;
}

int versionOf (std::uint64_t id)                { return (int) (id & 0xffff); }

std::vector<PlatterRun> platterRuns (const Voice& v)
{
    // What a mix says about the platter comes before what the item says.
    std::vector<PlatterRun> runs;
    const double inEnd = std::min (v.inEnd(), v.outStart);
    const bool mixDecides = v.in != nullptr && laneOf (v.in->inLanes, "platter") != nullptr;
    if (mixDecides)         addRuns (runs, v, v.in->inLanes, v.start, v.start, inEnd);
    addRuns (runs, v, v.lanes(), v.start, mixDecides ? inEnd : v.start, v.outStart);
    if (v.out != nullptr)   addRuns (runs, v, v.out->outLanes, v.outStart, v.outStart, v.end);
    return runs;
}

std::vector<Point> pathOf (const Voice& v, const std::vector<PlatterRun>& runs)
{
    std::vector<Point> path;
    const auto add = [&] (double set, double track)
    {
        if (path.empty() || std::abs (path.back().setBeat - set) > tiny || std::abs (path.back().trackBeat - track) > tiny) path.push_back ({ set, track });
    };

    const auto straight = [&] (double from, double to)
    {
        for (const auto& s : v.route.parts())
        {
            const double start = std::max (from, s.set), end = std::min (to, s.setEnd());
            if (end <= start + tiny) continue;
            add (start, s.track + (start - s.set) / v.ratio());
            add (end, s.track + (end - s.set) / v.ratio());
        }
    };

    double at = v.start;
    for (const auto& run : runs)
    {
        straight (at, run.start);
        for (const auto& p : run.points) add (p.setBeat, p.trackBeat);
        at = run.end;
    }

    straight (at, v.end);
    return path;
}

std::vector<engine::Segment> segmentsOf (const Voice& v, const std::vector<PlatterRun>& runs, const TempoMap& tempo, AssetRef asset)
{
    std::vector<engine::Segment> result;
    const bool keyLock = v.isLayer() || v.item->keyLock;
    const auto parts = shiftedParts (v);

    const auto finish = [&] (engine::Segment s, double start, double end)
    {
        s.id = segmentId (v.id, (int) result.size());
        s.start = std::llround (tempo.frameAt (start));
        s.end = std::llround (tempo.frameAt (end));
        s.asset = asset;
        s.track = (std::uint64_t) v.track->id;
        s.grid = v.track->analysis->grid;
        s.gain = matchingGain (*v.track->analysis);
        if (s.end <= s.start || s.anchors.size() < 2) return;

        // Two ways of playing the same place change over without a dip.
        if (! result.empty()) s.fadeIn = result.back().fadeOut;
        result.push_back (std::move (s));
    };

    const auto straight = [&] (double from, double to)
    {
        TapeWriter tape (v.track->analysis->grid, tempo.sampleRate(), v.ratio());

        for (const auto& s : parts)
        {
            const double start = std::max (from, s.set), end = std::min (to, s.setEnd());
            if (end > start + tiny) tape.add (start, s.track + (start - s.set) / v.ratio(), end - start, s.isRound);
        }

        engine::Segment s;
        s.pitch = keyLock ? engine::Pitch::keyLocked : engine::Pitch::vinyl;
        s.anchors = std::move (tape.anchors);
        s.tape = std::move (tape.spans);
        finish (std::move (s), from, to);
    };

    double at = v.start;
    for (const auto& run : runs)
    {
        if (run.start > at + tiny) straight (at, run.start);
        finish (platterSegment (v, run, tempo.sampleRate()), run.start, run.end);
        at = run.end;
    }

    if (v.end > at + tiny) straight (at, v.end);
    return result;
}
}
