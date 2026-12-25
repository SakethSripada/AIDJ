#include "plan/compile/Splice.h"
#include "plan/compile/LaneWriter.h"
#include "plan/compile/Tape.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace spritz::plan
{
namespace
{
using engine::LanePoint;
using engine::Segment;
using Native = LanePoint::Curve;

constexpr int piecesOfGlide = 16;
constexpr Frame never = std::numeric_limits<Frame>::max();

bool isSame (const LanePoint& a, const LanePoint& b)    { return a.at == b.at && a.value == b.value && a.curve == b.curve; }

/** Of a glide between two points, at `x` from 0 to 1. */
float between (const LanePoint& a, const LanePoint& b, double x)
{
    constexpr double quarter = std::numbers::pi / 2, silence = 0.001;

    switch (a.curve)
    {
        case Native::hold:              return a.value;
        case Native::linear:            break;
        case Native::smooth:            x = x * x * (3 - 2 * x); break;
        case Native::equalPowerIn:      x = std::sin (x * quarter); break;
        case Native::equalPowerOut:     x = 1 - std::cos (x * quarter); break;
        case Native::geometric:
        {
            const double from = std::max (silence, (double) a.value), to = std::max (silence, (double) b.value);
            return (float) (from * std::pow (to / from, x));
        }
    }

    return (float) (a.value + (b.value - a.value) * x);
}

/** Part of a glide, in points that need no more than the one after them. */
void writePart (std::vector<LanePoint>& points, const LanePoint& a, const LanePoint& b, Frame from, Frame until)
{
    const auto at = [&] (Frame f) { return between (a, b, (double) (f - a.at) / (double) (b.at - a.at)); };
    const bool staysInShape = a.curve == Native::linear || a.curve == Native::geometric;
    const int pieces = staysInShape ? 1 : piecesOfGlide;

    for (int i = 0; i < pieces; ++i)
    {
        const Frame f = from + (until - from) * i / pieces;
        points.push_back ({ f, at (f), staysInShape ? a.curve : Native::linear });
    }

    points.push_back ({ until, at (until), Native::hold });
}

/** `takesOver` is at the fence or later: until then the past keeps its last value. */
std::vector<LanePoint> joined (const std::vector<LanePoint>& past, const std::vector<LanePoint>& next, Frame fence, Frame takesOver)
{
    const auto isLater = [fence] (const LanePoint& p) { return p.at >= fence; };
    const auto pastEnd = std::find_if (past.begin(), past.end(), isLater), nextStart = std::find_if (next.begin(), next.end(), isLater);
    const auto count = pastEnd - past.begin();

    // The same up to here, and on the same way across the fence.
    if (count > 0 && count == nextStart - next.begin() && std::equal (past.begin(), pastEnd, next.begin(), isSame))
        if (std::prev (pastEnd)->curve == Native::hold || (pastEnd != past.end() && nextStart != next.end() && isSame (*pastEnd, *nextStart)))
            return next;

    std::vector<LanePoint> result (past.begin(), pastEnd);
    if (result.empty()) result.push_back ({ 0, past.front().value, Native::hold });

    if (! result.empty() && result.back().curve != Native::hold && pastEnd != past.end())
    {
        const auto a = result.back();
        result.pop_back();
        writePart (result, a, *pastEnd, a.at, fence);
    }

    if (takesOver > fence)
    {
        const auto rest = std::find_if (nextStart, next.end(), [takesOver] (const LanePoint& p) { return p.at >= takesOver; });
        if (takesOver == never) return result;
        if (const float value = laneValueAt (next, takesOver); laneValueAt (result, takesOver) != value && (rest == next.end() || rest->at > takesOver))
            result.push_back ({ takesOver, value, Native::hold });
        result.insert (result.end(), rest, next.end());
        return result;
    }

    if (nextStart != next.begin() && nextStart != next.end() && std::prev (nextStart)->curve != Native::hold && nextStart->at > fence)
    {
        writePart (result, *std::prev (nextStart), *nextStart, fence, nextStart->at);
        result.pop_back();                      // the point itself follows
    }
    else if (const float value = laneValueAt (next, fence); laneValueAt (result, fence) != value)
        result.push_back ({ fence, value, Native::hold });

    result.insert (result.end(), nextStart, next.end());
    return result;
}

bool playsTheSame (const Segment& a, const TempoMap& tempoA, const Segment& b, const TempoMap& tempoB, Frame until)
{
    if (a.track != b.track || a.pitch != b.pitch) return false;
    const Frame from = std::max (a.start, b.start), to = std::min ({ a.end, until });
    if (b.end < to) return false;

    constexpr int probes = 32;
    for (int i = 0; i <= probes; ++i)
    {
        const double frame = (double) from + (double) (to - from) * i / probes * (1 - 1.0e-9);
        if (std::abs (sourceFrameAt (a, tempoA, frame) - sourceFrameAt (b, tempoB, frame)) > 0.5) return false;
    }

    return true;
}

/** When the lanes of a deck begin to belong to the new plan. If what played there is taken away, it still
    fades out after the fence, and without its lanes a voice would come back as a whole track for that time. */
Frame lanesTakeOver (const engine::CompiledPlan& next, std::uint8_t scope, Frame fence)
{
    if (scope >= next.decks.size()) return fence;

    for (const auto& s : next.decks[scope])
        if (s.end > fence)
            return std::max (fence, s.start - lanesReadyBefore (next.tempo.sampleRate()));

    return never;
}

std::string nameOfOwner (const Segment& s)      { return "the track t" + std::to_string (s.track); }

std::vector<Segment> joined (const std::vector<Segment>& past, const std::vector<Segment>& next, const engine::CompiledPlan& a,
                             const engine::CompiledPlan& b, Frame fence, std::vector<std::string>& notices)
{
    std::vector<Segment> result;

    for (const auto& old : past)
    {
        if (old.start >= fence) continue;
        if (old.end <= fence) { result.push_back (old); continue; }

        const auto withoutVersion = [] (std::uint64_t id) { return id & ~std::uint64_t { 0xffff }; };
        const auto same = std::find_if (next.begin(), next.end(), [&] (auto& n) { return withoutVersion (n.id) == withoutVersion (old.id) && n.start < fence; });

        if (same != next.end() && playsTheSame (old, a.tempo, *same, b.tempo, fence))
        {
            result.push_back (*same);
            result.back().start = old.start;
            result.back().id = old.id;
            continue;
        }

        result.push_back (old);
        result.back().end = fence;

        if (same == next.end() || same->end <= fence) continue;
        result.push_back (*same);
        result.back().start = fence;
        result.back().id = withoutVersion (old.id) | (std::uint16_t) (versionOf (old.id) + 1);
        notices.push_back (nameOfOwner (old) + " jumps, because something was changed that is already playing");
    }

    for (const auto& n : next)
    {
        const bool isThere = std::any_of (result.begin(), result.end(), [&] (auto& r) { return (r.id >> 16) == (n.id >> 16); });
        if (isThere || n.end <= fence) continue;
        result.push_back (n);
        result.back().start = std::max (n.start, fence);
    }

    std::sort (result.begin(), result.end(), [] (auto& x, auto& y) { return x.start < y.start; });
    return result;
}
}

float laneValueAt (const std::vector<LanePoint>& points, Frame frame)
{
    if (points.empty()) return 0;
    const auto after = std::upper_bound (points.begin(), points.end(), frame, [] (Frame f, auto& p) { return f < p.at; });
    if (after == points.begin()) return points.front().value;
    const auto& here = *(after - 1);
    if (after == points.end() || after->at == here.at) return here.value;
    return between (here, *after, (double) (frame - here.at) / (double) (after->at - here.at));
}

double sourceFrameAt (const Segment& s, const TempoMap& tempo, double frame)
{
    const double beat = tempo.beatAt (frame);
    const auto next = std::upper_bound (s.anchors.begin() + 1, s.anchors.end() - 1, beat, [] (double b, auto& a) { return b < a.setBeat; });
    const auto &a = *(next - 1), &b = *next;
    const double tape = a.tapeFrame + (beat - a.setBeat) * (b.tapeFrame - a.tapeFrame) / (b.setBeat - a.setBeat);

    // A frame on a seam belongs to what follows. The tolerance keeps rounding from deciding that.
    constexpr double seam = 1.0e-3;
    for (const auto& span : s.tape)
        if (tape < span.tapeEnd() - seam || &span == &s.tape.back())
        {
            const double inside = tape - span.tapeStart;
            const double round = span.repeats > 1 ? std::clamp (std::floor ((inside + seam) / span.length), 0.0, span.repeats - 1.0) : 0.0;
            return span.sourceStart + inside - round * span.length;
        }

    return 0;
}

void keepPast (engine::CompiledPlan& next, const engine::CompiledPlan& current, std::vector<std::string>& notices)
{
    const auto fence = next.validFrom;
    next.decks.resize (std::max (next.decks.size(), current.decks.size()));

    for (std::size_t d = 0; d < current.decks.size(); ++d)
        next.decks[d] = joined (current.decks[d], next.decks[d], current, next, fence, notices);

    const auto laneFor = [] (const std::vector<engine::Lane>& lanes, engine::ParamId id)
    {
        const auto found = std::find_if (lanes.begin(), lanes.end(), [id] (auto& l) { return l.id == id; });
        return found == lanes.end() ? nullptr : &*found;
    };

    const auto untouched = [] (engine::ParamId id) { return std::vector<LanePoint> { { 0, engine::infoFor (id).defaultValue, Native::hold } }; };

    for (auto& lane : next.lanes)
    {
        const auto* old = laneFor (current.lanes, lane.id);
        lane.points = joined (old != nullptr ? old->points : untouched (lane.id), lane.points, fence, lanesTakeOver (next, lane.id.scope, fence));
    }

    for (const auto& old : current.lanes)
        if (laneFor (next.lanes, old.id) == nullptr)
            next.lanes.push_back ({ old.id, joined (old.points, untouched (old.id), fence, lanesTakeOver (next, old.id.scope, fence)) });

    std::erase_if (next.hits, [fence] (auto& h) { return h.at < fence; });
    for (const auto& h : current.hits) if (h.at < fence) next.hits.push_back (h);
    std::sort (next.hits.begin(), next.hits.end(), [] (auto& a, auto& b) { return a.at < b.at; });
}
}
