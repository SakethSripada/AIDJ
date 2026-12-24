#include "plan/compile/LaneWriter.h"
#include "plan/Curve.h"
#include "plan/Notation.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace aidj::plan
{
namespace
{
using engine::DeckParam;
using engine::LanePoint;

constexpr float sharedLoudness = -14.0f;
constexpr float mostBoost = 9.0f, mostCut = 15.0f, highestPeak = 3.0f;
constexpr double tiny = 1.0e-7;
constexpr double readyBefore = 0.05;            // seconds
constexpr int piecesOfGlide = 16;

float gainOf (float decibels)       { return std::pow (10.0f, decibels * 0.05f); }

double lastStep (const Lane& lane)  { return lane.curve.steps.empty() ? 0.0 : lane.curve.steps.back().endBar * 4; }

float baseValue (const Voice& v, engine::ParamId id, const engine::ParamInfo& info)
{
    const auto param = (DeckParam) id.index;
    if (param == DeckParam::semitones) return (float) (v.isLayer() ? v.layer->semitones : v.item->semitones);

    if (v.isLayer() && v.layer->stems != allStems)
    {
        const auto mask = v.layer->stems;

        if (v.track->hasStems)
        {
            for (int s = 0; s < numStems; ++s)
                if (id.index == engine::stemGain (0, (Stem) s).index)
                    return (mask >> s & 1) != 0 ? 1.0f : 0.0f;
        }
        else
        {
            // The nearest thing without stems: no lows unless they are asked for, and mids only for voice and melody.
            const bool lows = (mask & (maskOf (Stem::drums) | maskOf (Stem::bass))) != 0, mids = (mask & (maskOf (Stem::vocals) | maskOf (Stem::melody))) != 0;
            if (param == DeckParam::low && ! lows) return 0;
            if (param == DeckParam::mid && ! mids) return 0;
        }
    }

    return info.defaultValue;
}
}

float matchingGain (const TrackAnalysis& a)
{
    const float wanted = std::clamp (sharedLoudness - a.loudness, -mostCut, mostBoost);
    return gainOf (std::max (-mostCut, std::min (wanted, highestPeak - a.truePeak)));
}

ParamCourse::ParamCourse (const Voice& v, engine::ParamId id) : info (engine::infoFor (id)), start (v.start)
{
    const auto name = printedName (id);
    base = baseValue (v, id, info);

    if ((DeckParam) id.index == DeckParam::trim)
        factor = matchingGain (*v.track->analysis) * gainOf (v.isLayer() ? v.layer->gainDb : v.item->gainDb);

    const auto* in = v.in != nullptr ? laneOf (v.in->inLanes, name) : nullptr;
    const auto* own = laneOf (v.lanes(), name);
    const auto* out = v.out != nullptr ? laneOf (v.out->outLanes, name) : nullptr;

    // A lane decides until the next one does; the last value of a mix stays when nobody else says anything.
    double at = v.start;

    if (in != nullptr)
    {
        const double until = own != nullptr ? std::min (std::max (v.inEnd(), v.start + lastStep (*in)), v.outStart) : v.outStart;
        windows.push_back ({ &in->curve, v.start, v.start, until });
        at = until;
    }

    if (own != nullptr && at < v.outStart) windows.push_back ({ &own->curve, v.start, at, v.outStart });
    if (out != nullptr) windows.push_back ({ &out->curve, v.outStart, v.outStart, v.end });

    for (std::size_t i = 0; i < windows.size(); ++i) windows[i].until = i + 1 < windows.size() ? windows[i + 1].from : v.end;
}

const ParamCourse::Window* ParamCourse::windowAt (double beat) const
{
    const auto after = std::find_if (windows.begin(), windows.end(), [beat] (auto& w) { return w.from > beat + tiny; });
    return after == windows.begin() ? nullptr : &*(after - 1);
}

float ParamCourse::valueAt (double beat) const
{
    const auto* w = windowAt (beat);
    const float value = w == nullptr ? base : w->curve->valueAt ((std::min (beat, w->until) - w->origin) / 4, info.unit);
    return std::clamp (scaled (value), info.min, info.max);
}

void ParamCourse::write (std::vector<LanePoint>& points, const TempoMap& tempo, Frame readyAt) const
{
    const auto frameAt = [&] (double beat) { return std::max (readyAt, (Frame) std::llround (tempo.frameAt (beat))); };
    const auto clamped = [&] (float laneValue) { return std::clamp (scaled (laneValue), info.min, info.max); };
    // Steps are smoothed over a few milliseconds, which have to be over by the time the beat falls.
    const auto early = (Frame) std::llround (info.glideSeconds * tempo.sampleRate());

    float now = valueAt (start);
    points.push_back ({ readyAt, now, LanePoint::Curve::hold });

    const auto jump = [&] (double beat, float value)
    {
        if (value == now) return;
        const auto at = std::max ({ readyAt, points.back().at, frameAt (beat) - early });
        points.push_back ({ at, value, LanePoint::Curve::hold });
        now = value;
    };

    const auto glide = [&] (double from, double until, float target, LanePoint::Curve curve)
    {
        const auto begin = std::max (points.back().at, frameAt (from));
        if (points.back().at == begin && points.back().value == now) points.back().curve = curve;
        else points.push_back ({ begin, now, curve });
        points.push_back ({ std::max (begin, frameAt (until)), target, LanePoint::Curve::hold });
        now = target;
    };

    for (const auto& w : windows)
    {
        const auto barAt = [&] (double beat) { return (beat - w.origin) / 4; };
        jump (w.from, clamped (w.curve->valueAt (barAt (w.from), info.unit)));
        float before = w.curve->first;

        for (const auto& step : w.curve->steps)
        {
            const double from = w.origin + step.startBar * 4, until = w.origin + step.endBar * 4;
            const float source = std::exchange (before, step.value);
            if (from > w.until + tiny) break;             // right at the end still counts: steps come early
            if (until < w.from + tiny) continue;

            if (step.shape == Curve::Shape::jump || until - from < tiny) { jump (until, clamped (step.value)); continue; }

            const bool isWhole = from >= w.from - tiny && until <= w.until + tiny;
            const auto native = engineCurve (source, step.value, step.shape, info.unit);

            if (isWhole && native) { if (source != step.value) glide (from, until, clamped (step.value), *native); continue; }

            const double first = std::max (from, w.from), last = std::min (until, w.until);
            for (int i = 1; i <= piecesOfGlide; ++i)
            {
                const double a = first + (last - first) * (i - 1) / piecesOfGlide, b = first + (last - first) * i / piecesOfGlide;
                glide (a, b, clamped ((float) glideValue (source, step.value, (b - from) / (until - from), step.shape, info.unit)), LanePoint::Curve::linear);
            }
        }
    }
}

std::vector<engine::Lane> writeLanes (const Draft& draft, const TempoMap& tempo)
{
    std::vector<engine::Lane> lanes;

    for (int deck = 0; deck < engine::maxDecks; ++deck)
    {
        std::vector<const Voice*> voices;
        for (const auto& v : draft.voices) if (v.deck == deck) voices.push_back (&v);
        std::sort (voices.begin(), voices.end(), [] (auto* a, auto* b) { return a->start < b->start; });
        if (voices.empty()) continue;

        for (int index = 0; index < engine::numDeckParams; ++index)
        {
            const engine::ParamId id { (std::uint8_t) deck, (std::uint8_t) index };
            std::vector<ParamCourse> courses;
            for (const auto* v : voices) courses.emplace_back (*v, id);

            const bool isNeeded = index == (int) DeckParam::trim || std::any_of (courses.begin(), courses.end(), [] (auto& c) { return c.isMoved(); });
            if (! isNeeded) continue;

            engine::Lane lane { id, {} };
            Frame free = 0;

            for (std::size_t i = 0; i < courses.size(); ++i)
            {
                // Everything is set before the deck starts, or the first kick would be smoothed away.
                const auto start = (Frame) std::llround (tempo.frameAt (voices[i]->start));
                const auto ready = std::max (free, start - (Frame) (readyBefore * tempo.sampleRate()));
                courses[i].write (lane.points, tempo, ready);
                free = std::max (lane.points.back().at, (Frame) std::llround (tempo.frameAt (voices[i]->end)));
            }

            lanes.push_back (std::move (lane));
        }
    }

    return lanes;
}
}
