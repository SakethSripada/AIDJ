#include "plan/Notation.h"
#include "plan/compile/Voice.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace spritz::plan
{
namespace
{
constexpr double shortestLoop = 1.0 / 32;       // beats

std::string trackName (TrackId id)              { return "t" + std::to_string (id); }
std::string mixName (const Mix& m)              { return "x" + std::to_string (m.id); }

bool isTimeline (const CompileOptions& o)       { return o.current != nullptr && o.currentTimeline != nullptr; }

Result<TrackRef> trackFor (const std::string& who, TrackId id, const TrackSource& tracks)
{
    auto track = tracks.find (id);
    if (track == nullptr)               return Error { who + " plays " + trackName (id) + ", which isn't in the library" };
    if (track->analysis == nullptr)     return Error { who + " plays " + trackName (id) + ", which hasn't been analyzed yet; analyze it first" };
    if (! track->analysis->grid.isValid())
        return Error { who + " plays " + trackName (id) + ", whose beats aren't known; analyze it, or set its tempo by hand" };
    return track;
}

Status checkLanes (const std::string& who, const std::vector<Lane>& lanes)
{
    for (const auto& lane : lanes)
    {
        const auto* info = findLaneInfo (lane.param);
        if (info == nullptr) return Error { who + ": " + parseLane (lane.param, "0").error().message };
        if (info->id == "tempo") return Error { who + " has a lane for the tempo, which belongs to the set; write it on the mix itself" };
    }

    return Ok {};
}

template <class Thing>
Status checkRoute (const std::string& who, const Thing& thing)
{
    if (! (thing.tempoRatio >= 0.25 && thing.tempoRatio <= 4))
        return Error { who + ": a tempo ratio has to be 0.5, 1 or 2" };

    for (const auto& loop : thing.loops)
        if (! (loop.bars * 4 >= shortestLoop) || loop.times < 1 || loop.times > 1000)
            return Error { who + ": the loop at bar " + printBar (loop.bar) + " needs a length above 0 and between 1 and 1000 rounds" };

    return checkLanes (who, thing.lanes);
}

double lastBeat (const Track& track, bool ringsOut)
{
    const auto& a = *track.analysis;
    const double sounding = a.grid.beatAt (a.audibleEnd > 0 ? a.audibleEnd : std::max (a.seconds, track.seconds));
    if (a.bars <= 0) return sounding;
    return ringsOut ? std::max (a.bars * 4.0, sounding) : a.bars * 4.0;
}

/** The loop lane of a mix or an item, applied to the way of the track. */
Status applyLoops (Voice& voice, const std::vector<Lane>& lanes, double origin, double until, const std::string& who)
{
    const auto* lane = laneOf (lanes, "loop");
    if (lane == nullptr) return Ok {};

    struct Change { double at, beats; };
    std::vector<Change> changes { { origin, lane->curve.first } };
    for (const auto& s : lane->curve.steps) changes.push_back ({ origin + s.endBar * 4, s.value });

    if (! std::isfinite (until) && changes.back().beats > 0)
        return Error { who + ".loop never ends; turn it off at some bar, such as 33:off" };

    bool isLooping = false;
    for (std::size_t i = 0; i < changes.size(); ++i)
    {
        const double end = i + 1 < changes.size() ? changes[i + 1].at : until;
        const bool isOn = changes[i].beats > 0 && end > changes[i].at && (isLooping || changes[i].at < voice.route.end());
        const bool isLast = i + 1 == changes.size() || changes[i + 1].beats <= 0;
        if (isOn) voice.route.loop (changes[i].at, end, std::max (shortestLoop, changes[i].beats), ! isLooping, isLast);
        isLooping = isOn;
    }

    return Ok {};
}

/** Where a thing on top of an item is, or nothing if the item isn't heard there. */
std::optional<double> anchorOf (const Draft& draft, int over, double atBar)
{
    const auto* base = draft.find (over);
    if (base == nullptr) return {};
    const auto set = base->route.lastHeardAt (atBar * 4);
    return set && *set < base->end ? set : std::nullopt;
}

Status addLayers (Draft& draft, const SetPlan& plan, const TrackSource& tracks, const CompileOptions& options)
{
    std::vector<Voice> layers;

    for (const auto& layer : plan.layers)
    {
        Voice v;
        v.id = layer.id;
        v.layer = &layer;
        if (const auto s = checkRoute (v.name(), layer); ! s) return s.error();
        if (plan.item (layer.over) == nullptr) return Error { v.name() + " lies on i" + std::to_string (layer.over) + ", which isn't in the plan" };
        if (! (layer.bars > 0)) return Error { v.name() + " has no length" };

        const auto track = trackFor (v.name(), layer.track, tracks);
        if (! track) return track.error();
        v.track = *track;

        const auto at = anchorOf (draft, layer.over, layer.atBar);
        const auto* playing = isTimeline (options) ? options.currentTimeline->find (layer.id) : nullptr;
        v.hasBegun = playing != nullptr && playing->track == layer.track && playing->start < options.validFrom;

        if (! at && ! v.hasBegun)
        {
            draft.notices.push_back (v.name() + " isn't heard: i" + std::to_string (layer.over) + " has no bar " + printBar (layer.atBar) + " in this set");
            continue;
        }

        v.start = v.hasBegun ? playing->startBeat : *at;
        v.deck = v.hasBegun ? playing->deck : -1;
        v.route = Route (layer.loops, {}, layer.tempoRatio, std::min ((layer.inBar + layer.bars) * 4, lastBeat (*v.track, true)));
        v.route.enter (v.start, layer.inBar * 4);
        if (const auto s = applyLoops (v, layer.lanes, v.start, std::numeric_limits<double>::infinity(), v.name()); ! s) return s.error();
        if (v.route.parts().empty()) return Error { v.name() + " begins at bar " + printBar (layer.inBar) + " of " + trackName (layer.track) + ", which is over by then" };
        v.end = v.outStart = v.route.end();
        layers.push_back (std::move (v));
    }

    std::stable_sort (layers.begin(), layers.end(), [] (auto& a, auto& b) { return a.start < b.start; });
    for (auto& l : layers) draft.voices.push_back (std::move (l));
    return Ok {};
}

Status checkMixes (const SetPlan& plan)
{
    for (const auto& mix : plan.mixes)
    {
        const auto* from = plan.item (mix.from);
        const auto* next = from != nullptr ? plan.after (mix.from) : nullptr;
        if (next == nullptr || next->id != mix.to)
            return Error { mixName (mix) + " goes from i" + std::to_string (mix.from) + " to i" + std::to_string (mix.to) + ", but the one doesn't follow the other" };
        if (&mix != plan.mixInto (mix.to)) return Error { mixName (mix) + " is the second mix into i" + std::to_string (mix.to) + "; remove one of them" };
        if (! (mix.bars >= 0 && mix.bars <= 1000) || ! (mix.switchBar >= 0 && mix.switchBar <= mix.bars))
            return Error { mixName (mix) + " switches at bar " + printBar (mix.switchBar) + ", which isn't in its " + printBar (mix.bars + 1) + " bars" };
        if (const auto s = checkLanes (mixName (mix) + ".out", mix.outLanes); ! s) return s;
        if (const auto s = checkLanes (mixName (mix) + ".in", mix.inLanes); ! s) return s;
    }

    return Ok {};
}

/** Where the mix out of an item begins; its way is complete by then. */
Result<double> findMixOut (const Voice& v)
{
    const auto at = v.route.lastHeardAt (v.out->atBar * 4);
    if (at) return *at;

    const auto bar = printBar (v.out->atBar);
    const double first = v.route.trackAt (v.start);
    if (v.out->atBar * 4 < first)
        return Error { mixName (*v.out) + " begins at bar " + bar + " of " + v.name() + ", which is entered later, at " + printBar (first / 4) };
    return Error { mixName (*v.out) + " begins at bar " + bar + " of " + v.name() + ", which isn't heard: it ends at " + printBar (v.route.trackAt (v.route.end()) / 4) };
}
}

const Lane* laneOf (const std::vector<Lane>& lanes, std::string_view name)
{
    const auto found = std::find_if (lanes.rbegin(), lanes.rend(), [name] (auto& l) { return printedLaneName (l.param) == name; });
    return found == lanes.rend() ? nullptr : &*found;
}

const Voice* Draft::find (int id) const
{
    const auto found = std::find_if (voices.begin(), voices.end(), [id] (auto& v) { return v.id == id; });
    return found == voices.end() ? nullptr : &*found;
}

double fenceBeat (const CompileOptions& options)
{
    if (options.current == nullptr || options.validFrom <= options.start) return -std::numeric_limits<double>::infinity();
    return options.current->tempo.beatAt ((double) options.validFrom);
}

Result<Draft> layOut (const SetPlan& plan, const TrackSource& tracks, const CompileOptions& options)
{
    if (const auto s = checkMixes (plan); ! s) return s.error();

    Draft draft;
    draft.voices.reserve (plan.items.size() + plan.layers.size());      // MixSpan points into it
    const double fence = fenceBeat (options);

    for (std::size_t i = 0; i < plan.items.size(); ++i)
    {
        const auto& item = plan.items[i];
        Voice v;
        v.id = item.id;
        v.item = &item;
        v.in = plan.mixInto (item.id);
        v.out = plan.mixOutOf (item.id);
        if (const auto s = checkRoute (v.name(), item); ! s) return s.error();

        const auto track = trackFor (v.name(), item.track, tracks);
        if (! track) return track.error();
        v.track = *track;

        const auto* playing = isTimeline (options) ? options.currentTimeline->find (item.id) : nullptr;
        if (playing != nullptr && playing->track != item.track) playing = nullptr;
        v.hasBegun = playing != nullptr && playing->start < options.validFrom;

        const auto* before = i > 0 ? &draft.voices.back() : nullptr;
        if (v.hasBegun)             { v.start = playing->startBeat; v.deck = playing->deck; }
        else if (before != nullptr) v.start = v.in != nullptr ? before->outStart : before->end;
        else                        v.start = playing != nullptr ? playing->startBeat : std::max (0.0, fence);

        const bool isLast = i + 1 == plan.items.size();
        const double out = v.out == nullptr && item.outBar > 0 ? item.outBar * 4 : lastBeat (*v.track, isLast);
        const double entry = (v.in != nullptr ? v.in->inBar : item.inBar) * 4;
        v.route = Route (item.loops, item.skips, item.tempoRatio, std::min (out, lastBeat (*v.track, isLast)));
        v.route.enter (v.start, entry);
        if (v.route.parts().empty())
            return Error { v.name() + " is entered at bar " + printBar (entry / 4) + " of " + trackName (item.track) + ", where it is already over" };

        if (v.in != nullptr)
            if (const auto s = applyLoops (v, v.in->inLanes, v.start, v.inEnd(), mixName (*v.in) + ".in"); ! s) return s.error();
        if (const auto s = applyLoops (v, item.lanes, v.start, std::numeric_limits<double>::infinity(), v.name()); ! s) return s.error();

        if (v.out != nullptr)
        {
            const auto at = findMixOut (v);
            if (! at) return at.error();
            v.outStart = *at;

            // If the next one plays already, the mix began where it did, whatever the document says by now.
            const auto* next = isTimeline (options) ? options.currentTimeline->find (v.out->to) : nullptr;
            const auto* following = plan.item (v.out->to);
            if (next != nullptr && next->start < options.validFrom && next->track == following->track) v.outStart = next->startBeat;

            const double end = v.outStart + v.out->bars * 4;
            if (const auto s = applyLoops (v, v.out->outLanes, v.outStart, end, mixName (*v.out) + ".out"); ! s) return s.error();
            v.route.stopAt (end);
            v.end = std::max (v.route.end(), v.outStart);
        }
        else v.end = v.outStart = v.route.end();

        draft.voices.push_back (std::move (v));
    }

    draft.items = draft.voices.size();

    for (std::size_t i = 1; i < draft.items; ++i)
        if (const auto* mix = draft.voices[i].in)
        {
            const double at = draft.voices[i].start;
            draft.mixes.push_back ({ mix, &draft.voices[i - 1], &draft.voices[i], at, at + mix->switchBar * 4, at + mix->bars * 4 });
        }

    if (const auto s = addLayers (draft, plan, tracks, options); ! s) return s.error();
    return draft;
}

Status assignDecks (Draft& draft, const CompileOptions& options)
{
    const int decks = std::clamp (options.decks, 1, engine::maxDecks);

    const auto isFree = [&] (int deck, const Voice& wanted)
    {
        return std::none_of (draft.voices.begin(), draft.voices.end(), [&] (auto& v)
                             { return &v != &wanted && v.deck == deck && v.start < wanted.end && wanted.start < v.end; });
    };

    const auto choose = [&] (Voice& v, int first, int avoided)
    {
        for (int i = 0; i < decks && v.deck < 0; ++i)
        {
            const int deck = (first + i) % decks;
            const bool isTaken = (options.takenDecks >> deck & 1u) != 0;
            if (deck != avoided && ! isTaken && isFree (deck, v)) v.deck = deck;
        }
    };

    int previous = -1;

    for (auto& v : draft.voices)
    {
        const int first = v.isLayer() && decks > 2 ? 2 : 0;
        if (v.deck < 0) choose (v, first, v.isLayer() ? -1 : previous);
        if (v.deck < 0) choose (v, first, -1);
        if (v.deck < 0) return Error { "there is no free deck for " + v.name() + ": too many tracks play at once there" };
        if (! v.isLayer()) previous = v.deck;
    }

    return Ok {};
}
}
