#include "plan/Compile.h"
#include "plan/Moves.h"
#include "plan/compile/LaneWriter.h"
#include "plan/compile/Splice.h"
#include "plan/compile/Tape.h"
#include "plan/compile/Voice.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace spritz::plan
{
namespace
{
/** The sound of a track. What plays already has it, even if nobody hands it in again. */
AssetRef assetFor (TrackId track, const CompileOptions& options)
{
    if (options.asset)
        if (auto asset = options.asset (track))
            return asset;

    if (options.current != nullptr)
        for (const auto& deck : options.current->decks)
            for (const auto& s : deck)
                if (s.track == (std::uint64_t) track && s.asset != nullptr)
                    return s.asset;

    return nullptr;
}

/** The hits, as far as their item is heard there and their sound is known. */
std::vector<engine::Hit> placeHits (const SetPlan& plan, const Draft& draft, const TempoMap& tempo, const CompileOptions& options, std::vector<std::string>& notices)
{
    std::vector<engine::Hit> result;

    for (const auto& hit : plan.hits)
    {
        const auto name = "h" + std::to_string (hit.id);
        const auto* base = draft.find (hit.over);
        const auto beat = base != nullptr ? base->route.lastHeardAt (hit.atBar * 4) : std::nullopt;
        if (! beat || *beat > base->end + 1.0e-6)
        {
            notices.push_back (name + " isn't heard: that part of i" + std::to_string (hit.over) + " isn't in the set");
            continue;
        }

        auto sound = options.sample ? options.sample (hit.sample) : nullptr;
        if (sound == nullptr)
        {
            if (options.sample) notices.push_back (name + ": there is no sample '" + hit.sample + "'");
            continue;
        }

        engine::Hit h;
        h.id = (std::uint64_t) hit.id;
        h.at = std::llround (tempo.frameAt (*beat));
        h.length = sound->frames();
        h.gain = std::pow (10.0f, hit.gainDb * 0.05f);

        if (hit.endsThere)
        {
            // A riser that doesn't fit before its end any more comes in where it is by then.
            h.at -= h.length;
            const Frame earliest = std::max (options.start, options.current != nullptr ? options.validFrom : options.start);
            const bool isPlaying = options.current != nullptr && std::any_of (options.current->hits.begin(), options.current->hits.end(), [&] (auto& old) { return old.id == h.id && old.at == h.at; });
            if (const Frame missed = earliest - h.at; missed > 0 && ! isPlaying) { h.at += missed; h.offset = missed; h.length -= missed; }
            if (h.length <= 0) continue;
        }

        h.asset = std::move (sound);
        result.push_back (std::move (h));
    }

    std::sort (result.begin(), result.end(), [] (auto& a, auto& b) { return a.at < b.at; });
    return result;
}
}

double Timeline::Place::trackBeatAt (double beat) const
{
    if (path.empty()) return 0;
    if (beat < path.front().setBeat) return path.front().trackBeat;
    const auto after = std::upper_bound (path.begin(), path.end(), beat, [] (double b, auto& p) { return b < p.setBeat; });
    if (after == path.end()) return path.back().trackBeat;
    const auto &a = *(after - 1), &b = *after;
    return a.trackBeat + (beat - a.setBeat) * (b.trackBeat - a.trackBeat) / (b.setBeat - a.setBeat);
}

const Timeline::Place* Timeline::find (int id) const
{
    const auto found = std::find_if (places.begin(), places.end(), [id] (auto& p) { return p.id == id; });
    return found == places.end() ? nullptr : &*found;
}

const Timeline::MixPlace* Timeline::findMix (int id) const
{
    const auto found = std::find_if (mixes.begin(), mixes.end(), [id] (auto& m) { return m.id == id; });
    return found == mixes.end() ? nullptr : &*found;
}

Result<Compiled> compile (const SetPlan& document, const TrackSource& tracks, const CompileOptions& options)
{
    std::vector<std::string> unheard;
    const auto performed = document.gestures.empty() ? SetPlan {} : performMoves (document, tracks, unheard);
    const auto& plan = document.gestures.empty() ? document : performed;

    if (! (options.sampleRate > 0)) return Error { "a plan needs a sample rate" };
    if (options.validFrom % engine::quantum != 0) return Error { "a plan can only begin to apply at a multiple of " + std::to_string (engine::quantum) + " frames" };

    auto draft = layOut (plan, tracks, options);
    if (! draft) return draft.error();
    if (const auto s = assignDecks (*draft, options); ! s) return s.error();
    const auto tempo = planTempo (plan, *draft, options);
    if (! tempo) return tempo.error();

    Compiled compiled;
    auto made = std::make_shared<engine::CompiledPlan>();
    auto timeline = std::make_shared<Timeline>();
    const auto frameAt = [&] (double beat) { return (Frame) std::llround (tempo->frameAt (beat)); };

    made->revision = options.revision;
    made->validFrom = options.validFrom;
    made->tempo = timeline->tempo = *tempo;
    made->decks.resize ((std::size_t) std::clamp (options.decks, 1, engine::maxDecks));
    timeline->end = options.start;
    Frame firstMissing = std::numeric_limits<Frame>::max();

    for (const auto& v : draft->voices)
    {
        const auto runs = platterRuns (v);
        const Frame start = frameAt (v.start), end = frameAt (v.end);
        timeline->places.push_back ({ v.id, v.track->id, v.deck, v.isLayer(), v.start, v.end, start, end, pathOf (v, runs) });
        timeline->endBeat = std::max (timeline->endBeat, v.end);
        timeline->end = std::max (timeline->end, end);

        if (auto asset = assetFor (v.track->id, options))
        {
            auto& deck = made->decks[(std::size_t) v.deck];
            for (auto& s : segmentsOf (v, runs, *tempo, asset)) deck.push_back (std::move (s));
            continue;
        }

        if (std::find (compiled.notLoaded.begin(), compiled.notLoaded.end(), v.track->id) == compiled.notLoaded.end()) compiled.notLoaded.push_back (v.track->id);
        if (! v.isLayer()) firstMissing = std::min (firstMissing, start);
    }

    const auto byStart = [] (auto& a, auto& b) { return a.start < b.start; };
    std::stable_sort (timeline->places.begin(), timeline->places.end(), byStart);
    for (auto& deck : made->decks) std::sort (deck.begin(), deck.end(), byStart);

    for (const auto& m : draft->mixes)
        timeline->mixes.push_back ({ m.mix->id, m.start, m.change, m.end, frameAt (m.start), frameAt (m.change), frameAt (m.end) });

    compiled.notices = findNotices (*draft, *tempo, options);
    compiled.notices.insert (compiled.notices.end(), unheard.begin(), unheard.end());
    made->lanes = writeLanes (*draft, *tempo);
    made->hits = placeHits (plan, *draft, *tempo, options, compiled.notices);
    if (options.current != nullptr && options.validFrom > options.start) keepPast (*made, *options.current, compiled.notices);

    // Nothing is planned beyond a track that isn't there yet, so the engine knows to keep the one before going.
    made->plannedUntil = std::min (timeline->end, firstMissing);
    compiled.plan = std::move (made);
    compiled.timeline = std::move (timeline);
    return compiled;
}
}
