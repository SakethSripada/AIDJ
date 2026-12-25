#include "dsp/core/Numbers.h"
#include "plan/Curve.h"
#include "plan/Notation.h"
#include "plan/Styles.h"
#include "plan/compile/Voice.h"
#include <algorithm>
#include <cmath>
#include <limits>

/** How the tempo gets from one track to the next. While one plays alone it has its own tempo, or whatever
    the last mix has set. Differences up to 3 % glide by during the mix. Up to 16 % the tracks meet half way:
    the old one drifts there beforehand, slower than anybody notices, and the new one drifts home afterwards.
    Beyond that nothing sounds natural, and the tempo jumps at the switch. */
namespace spritz::plan
{
namespace
{
constexpr double nothing = 0.0002, glidesBy = 0.03, meets = 0.16;
constexpr double unnoticed = 0.0015, noticeable = 0.005;        // change per bar
constexpr double closest = 1.0e-6;                              // beats between two points

/** Tempo points in the making. */
class Points
{
public:
    explicit Points (double bpm)                { list.push_back ({ 0, bpm, false }); }

    double bpm() const                          { return list.back().bpm; }
    double beat() const                         { return list.back().beat; }

    void jump (double at, double to)
    {
        if (at <= list.back().beat + closest)
        {
            // The first point can simply change. After a glide the jump needs a point of its own.
            const bool endsGlide = list.size() > 1 && list[list.size() - 2].glidesToNext;
            if (! endsGlide) { list.back().bpm = to; return; }
            at = list.back().beat + 2 * closest;
        }

        list.push_back ({ at, to, false });
    }

    void glide (double from, double until, double to)
    {
        from = std::max (from, list.back().beat);
        if (until - from < closest) { jump (from, to); return; }
        if (std::abs (to / bpm() - 1) < 1.0e-9) return;
        if (from > list.back().beat + closest) list.push_back ({ from, bpm(), false });
        list.back().glidesToNext = true;
        list.push_back ({ until, to, false });
    }

    std::vector<TempoMap::Point> list;
};

void follow (Points& points, const Curve& curve, double start)
{
    using Unit = engine::ParamInfo::Unit;
    if (std::abs (curve.first - points.bpm()) > 1.0e-4) points.jump (start, curve.first);

    for (const auto& step : curve.steps)
    {
        const double from = start + step.startBar * 4, until = start + step.endBar * 4, before = points.bpm();
        if (step.shape == Curve::Shape::jump) { points.jump (until, step.value); continue; }

        const int pieces = step.shape == Curve::Shape::glide ? 1 : 8;
        for (int i = 1; i <= pieces; ++i)
            points.glide (from + (until - from) * (i - 1) / pieces, from + (until - from) * i / pieces,
                          glideValue (before, step.value, (double) i / pieces, step.shape, Unit::beats));
    }
}

double barsFor (double ratio, double perBar)    { return std::abs (std::log (ratio)) / perBar; }

void meet (Points& points, const MixSpan& mix, double target, double nextMix)
{
    const double middle = std::sqrt (points.bpm() * target);
    const double alone = std::max (0.0, (mix.start - points.beat()) / 4);

    // On the way there: unnoticed if there is time, otherwise as far as is decent, and the rest in the mix.
    const double wanted = std::ceil (barsFor (middle / points.bpm(), unnoticed)), bars = std::min (wanted, alone);
    const double reach = std::min (1.0, bars * noticeable / barsFor (middle / points.bpm(), 1.0));
    if (bars >= 1) points.glide (mix.start - bars * 4, mix.start, points.bpm() * std::pow (middle / points.bpm(), reach));
    points.glide (mix.start, std::max (mix.change, mix.start + closest), middle);

    // Home again, in the first half of the time that the new one has for itself.
    const double room = std::floor ((nextMix - mix.end) / 8);
    const double back = std::min (std::max (8.0, std::ceil (barsFor (target / middle, unnoticed))), room);
    if (back >= 4) points.glide (mix.end, mix.end + back * 4, target);
}

/** Leaves everything before the fence as it is in `current`, and gets from there to what is planned. */
std::vector<TempoMap::Point> keepPast (const std::vector<TempoMap::Point>& planned, const TempoMap& ahead, const CompileOptions& options)
{
    const auto& past = options.current->tempo;
    const double fence = past.beatAt ((double) options.validFrom);

    const auto old = past.points();
    std::vector<TempoMap::Point> result;
    for (const auto& p : old) if (p.beat < fence - closest) result.push_back (p);

    // Nothing to do if both agree up to the next point after the fence.
    const auto same = result.size() + 1;
    const bool planHasMore = planned.size() > result.size() && planned[result.size()].beat < fence - closest;
    const bool isSame = ! planHasMore && planned.size() >= result.size() && std::equal (result.begin(), result.end(), planned.begin())
                        && (result.empty() || ! result.back().glidesToNext || (old.size() >= same && planned.size() >= same && old[same - 1] == planned[same - 1]));
    if (isSame) return planned;

    const double now = past.bpmAt ((double) options.validFrom);
    const auto plannedAt = [&] (double beat) { return ahead.bpmAt (ahead.frameAt (beat)); };
    const auto pointAfter = [&] (double beat) { return std::find_if (planned.begin(), planned.end(), [beat] (auto& p) { return p.beat > beat + closest; }); };

    // In time for the next point of the plan, but no faster than is decent, unless the tempo jumps anyway.
    auto next = pointAfter (fence);
    const double inTime = next != planned.end() ? next->beat : std::numeric_limits<double>::infinity();
    const double calm = fence + std::max (8.0, barsFor (plannedAt (fence) / now, unnoticed)) * 4;
    const double decent = fence + 4 * barsFor (plannedAt (std::min (inTime, calm)) / now, noticeable);
    double until = std::max (std::min (inTime, calm), decent);

    const auto isJump = [&] (auto p) { return p != planned.begin() && ! std::prev (p)->glidesToNext && std::prev (p)->bpm != p->bpm; };
    for (auto p = next; p != planned.end() && p->beat <= until; ++p)
        if (isJump (p)) until = p->beat - 2 * closest;

    next = pointAfter (until - closest / 2);
    const bool isMidGlide = next != planned.begin() && std::prev (next)->glidesToNext;

    const bool hasWay = until > fence + closest;
    result.push_back ({ fence, now, hasWay });
    if (hasWay && (next == planned.end() || until < next->beat - closest / 2)) result.push_back ({ until, plannedAt (until), isMidGlide });
    result.insert (result.end(), next, planned.end());
    return result;
}

/** The tempo that the set is at or on its way to, for plans whose past has been taken off. */
double tempoUnderWay (const CompileOptions& options)
{
    const auto points = options.current->tempo.points();
    const double fence = fenceBeat (options);
    const auto next = std::find_if (points.begin(), points.end(), [&] (auto& p) { return p.beat > fence; });
    const bool isGliding = next != points.begin() && next != points.end() && std::prev (next)->glidesToNext;
    return isGliding ? next->bpm : options.current->tempo.bpmAt ((double) options.validFrom);
}
}

Result<TempoMap> planTempo (const SetPlan& plan, const Draft& draft, const CompileOptions& options)
{
    const auto items = draft.itemVoices();
    if (items.empty()) return TempoMap::make (std::vector<TempoMap::Point> { { 0, plan.startBpm > 0 ? plan.startBpm : 120, false } }, options.sampleRate, (double) options.start);

    const bool pastIsGone = items.front().start > 0 && options.current != nullptr && options.validFrom > options.start;
    Points points (pastIsGone ? tempoUnderWay (options) : plan.startBpm > 0 ? plan.startBpm : items.front().bpm());

    for (std::size_t i = 1; i < items.size(); ++i)
    {
        const auto& voice = items[i];
        const double target = voice.bpm(), nextMix = voice.outStart;
        const auto span = std::find_if (draft.mixes.begin(), draft.mixes.end(), [&] (auto& m) { return m.to == &voice; });
        const auto mix = span != draft.mixes.end() ? *span : MixSpan { nullptr, &items[i - 1], &voice, voice.start, voice.start, voice.start };

        if (mix.mix != nullptr && mix.mix->tempo)
        {
            const auto& curve = *mix.mix->tempo;
            const auto isWrong = [] (float bpm) { return ! (bpm >= 20 && bpm <= 400); };
            if (isWrong (curve.first) || std::any_of (curve.steps.begin(), curve.steps.end(), [&] (auto& s) { return isWrong (s.value); }))
                return Error { "x" + std::to_string (mix.mix->id) + ".tempo has to stay between 20 and 400 BPM" };
            follow (points, curve, mix.start);
            continue;
        }

        const auto* style = mix.mix != nullptr && ! mix.mix->style.empty() ? findStyle (mix.mix->style) : nullptr;
        const auto move = mix.end - mix.start < closest ? TempoMove::atSwitch : style != nullptr ? style->tempo : TempoMove::blend;
        const double step = std::abs (target / points.bpm() - 1);
        if (step < nothing) continue;

        if (move == TempoMove::during)                              points.glide (mix.start, std::max (mix.change, mix.start + 4), target);
        else if (move == TempoMove::atSwitch || step > meets)       points.jump (mix.change, target);
        else if (step <= glidesBy)                                  points.glide (mix.start, std::max (mix.end, std::min (mix.start + 32, nextMix)), target);
        else                                                        meet (points, mix, target, nextMix);
    }

    auto map = TempoMap::make (points.list, options.sampleRate, (double) options.start);
    if (! map || options.current == nullptr || options.validFrom <= options.start) return map;
    return TempoMap::make (keepPast (points.list, *map, options), options.sampleRate, options.current->tempo.firstFrame());
}
}
