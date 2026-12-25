#include "Changes.h"
#include "base/Text.h"
#include "control/script/MixPlaces.h"
#include "control/script/PlanText.h"
#include "control/script/Values.h"
#include "plan/Notation.h"
#include <algorithm>
#include <cmath>

namespace spritz::control
{
using namespace plan;

namespace
{
/** Collects the changes of one thing. */
struct Collector
{
    std::vector<Change>& changes;
    std::string object;

    void field (const std::string& name, bool isSame, double fromBar, const std::string& text, double laterBeats = 0)
    {
        if (! isSame) changes.push_back ({ object, name, object + " " + text, fromBar, laterBeats });
    }

    void value (const std::string& name, const std::string& before, const std::string& after, double fromBar)
    {
        field (name, before == after, fromBar, name + " " + before + " > " + after);
    }
};

double firstDifference (const Curve& a, const Curve& b)
{
    if (a.first != b.first) return 0;
    std::size_t i = 0;
    while (i < a.steps.size() && i < b.steps.size() && a.steps[i] == b.steps[i]) ++i;

    double bar = 1.0e9;
    for (auto* c : { &a, &b }) if (i < c->steps.size()) bar = std::min (bar, c->steps[i].startBar);
    return bar;
}

const Lane* laneNamed (const std::vector<Lane>& lanes, const std::string& param)
{
    const auto found = std::find_if (lanes.begin(), lanes.end(), [&] (auto& l) { return l.param == param; });
    return found == lanes.end() ? nullptr : &*found;
}

/** Lanes that a style wrote aren't reported by themselves, since nobody asked for them one by one. */
void compareLanes (Collector out, const std::vector<Lane>& before, const std::vector<Lane>& after, const std::string& prefix, double origin)
{
    for (auto& lane : after)
    {
        if (lane.isFromStyle) continue;
        const auto* old = laneNamed (before, lane.param);
        const bool isSame = old != nullptr && ! old->isFromStyle && old->curve == lane.curve;
        out.field (prefix + lane.param, isSame, origin, shortened (prefix + print (lane), 100),
                   4 * (old != nullptr ? firstDifference (old->curve, lane.curve) : firstDifference (Curve { lane.curve.first, {} }, lane.curve)));
    }

    for (auto& lane : before)
        if (const auto* now = laneNamed (after, lane.param); ! lane.isFromStyle && (now == nullptr || now->isFromStyle))
            out.field (prefix + lane.param, false, origin, prefix + lane.param + " back to the style");
}

/** The bar at whose loop two lists begin to play differently, and how many beats after it. */
std::pair<double, double> firstDifference (const std::vector<Loop>& a, const std::vector<Loop>& b)
{
    std::size_t i = 0;
    while (i < a.size() && i < b.size() && a[i] == b[i]) ++i;

    // The same loop, but another number of rounds: the rounds that both have are the same.
    if (i < a.size() && i < b.size() && a[i].bar == b[i].bar && a[i].bars == b[i].bars)
        return { a[i].bar, a[i].bars * 4 * std::min (a[i].times, b[i].times) };

    double bar = 1.0e9;
    for (auto* l : { &a, &b }) if (i < l->size()) bar = std::min (bar, (*l)[i].bar + (*l)[i].bars);
    return { bar, 0 };
}

void compare (Collector out, const Item& a, const Item& b)
{
    if (a.track != b.track)
    {
        out.field ("track", false, a.inBar, refOf ('t', a.track) + " > " + refOf ('t', b.track));
        return;
    }

    std::string loops, skips;
    for (auto& l : b.loops) loops += " " + loopText (l);
    for (auto& s : b.skips) skips += " " + printBar (s.fromBar) + ">" + printBar (s.toBar);
    double firstSkip = 1.0e9;
    for (auto* list : { &a.skips, &b.skips }) for (auto& s : *list) firstSkip = std::min (firstSkip, s.fromBar);

    out.value ("in", printBar (a.inBar), printBar (b.inBar), std::min (a.inBar, b.inBar));
    out.value ("out", a.outBar > 0 ? printBar (a.outBar) : "end", b.outBar > 0 ? printBar (b.outBar) : "end",
               a.outBar <= 0 ? b.outBar : b.outBar <= 0 ? a.outBar : std::min (a.outBar, b.outBar));
    const auto [loopBar, laterBeats] = firstDifference (a.loops, b.loops);
    out.field ("loops", a.loops == b.loops, loopBar, "loops:" + (loops.empty() ? " none" : loops), laterBeats * b.tempoRatio);
    out.field ("skips", a.skips == b.skips, firstSkip, "skips:" + (skips.empty() ? " none" : skips));
    out.value ("key", std::to_string (a.semitones), std::to_string (b.semitones), a.inBar);
    out.value ("gain", printDecibels (a.gainDb), printDecibels (b.gainDb), a.inBar);
    out.value ("beats", printBars (a.tempoRatio), printBars (b.tempoRatio), a.inBar);
    out.value ("keylock", a.keyLock ? "on" : "off", b.keyLock ? "on" : "off", a.inBar);
    compareLanes (out, a.lanes, b.lanes, "", b.inBar);
}

void compare (Collector out, const Mix& a, const Mix& b)
{
    out.value ("at", printBar (a.atBar), printBar (b.atBar), std::min (0.0, b.atBar - a.atBar));
    out.value ("in", printBar (a.inBar), printBar (b.inBar), 0);
    out.value ("len", printBars (a.bars), printBars (b.bars), 0);
    out.value ("switch", printBar (a.switchBar), printBar (b.switchBar), 0);
    out.value ("style", a.style.empty() ? "none" : a.style, b.style.empty() ? "none" : b.style, 0);
    out.field ("tempo", a.tempo == b.tempo, a.tempo && b.tempo ? firstDifference (*a.tempo, *b.tempo) : 0,
               "tempo " + (b.tempo ? print (*b.tempo, *findLaneInfo ("tempo")) : "by the style"));
    out.field ("intended", a.intended == b.intended, 1.0e9, "intended changed");
    compareLanes (out, a.outLanes, b.outLanes, "out.", 0);
    compareLanes (out, a.inLanes, b.inLanes, "in.", 0);
}

void compare (Collector out, const Layer& a, const Layer& b)
{
    auto same = b;
    same.author = a.author;
    same.why = a.why;
    out.field ("layer", a == same, std::min (a.atBar, b.atBar), refOf ('t', b.track) + " " + layerDetails (b));
}

void compare (Collector out, const Hit& a, const Hit& b)
{
    out.field ("hit", a == b, std::min (a.atBar, b.atBar), hitText (b).substr (out.object.size() + 1));
}

void compare (Collector out, const Gesture& a, const Gesture& b)
{
    out.field ("move", a == b, std::min (a.atBar, b.atBar), gestureText (b).substr (out.object.size() + 1));
}

double startOf (const Item& i)      { return i.inBar; }
double startOf (const Mix&)         { return 0; }
double startOf (const Layer& l)     { return l.atBar; }
double startOf (const Hit& h)       { return h.atBar; }
double startOf (const Gesture& g)   { return g.atBar; }

std::string describe (const Item& i)    { return refOf ('i', i.id) + " " + refOf ('t', i.track) + " " + itemDetails (i, nullptr); }
std::string describe (const Mix& m)     { return mixLine (m); }
std::string describe (const Layer& l)   { return refOf ('l', l.id) + " " + refOf ('t', l.track) + " over " + refOf ('i', l.over) + "@" + printBar (l.atBar); }
std::string describe (const Hit& h)     { return hitText (h); }
std::string describe (const Gesture& g) { return gestureText (g); }

template <class Thing>
void compareAll (std::vector<Change>& changes, char letter, const std::vector<Thing>& before, const std::vector<Thing>& after)
{
    const auto withId = [] (const std::vector<Thing>& list, int id)
    {
        const auto found = std::find_if (list.begin(), list.end(), [id] (auto& x) { return x.id == id; });
        return found == list.end() ? nullptr : &*found;
    };

    for (auto& thing : after)
    {
        if (const auto* old = withId (before, thing.id)) compare (Collector { changes, refOf (letter, thing.id) }, *old, thing);
        else changes.push_back ({ refOf (letter, thing.id), "", "new " + describe (thing), startOf (thing), 0, true, false });
    }

    for (auto& thing : before)
        if (withId (after, thing.id) == nullptr)
            changes.push_back ({ refOf (letter, thing.id), "", refOf (letter, thing.id) + " is gone", startOf (thing), 0, false, true });
}

/** Items whose neighbor to the left is another one than before, although both were there already. */
void compareOrder (std::vector<Change>& changes, const SetPlan& before, const SetPlan& after)
{
    std::vector<int> old, now;
    for (auto& i : before.items) if (after.item (i.id) != nullptr) old.push_back (i.id);
    for (auto& i : after.items) if (before.item (i.id) != nullptr) now.push_back (i.id);

    for (std::size_t i = 0; i < now.size(); ++i)
        if (old[i] != now[i])
        {
            const auto text = refOf ('i', now[i]) + (i == 0 ? " is first now" : " comes after " + refOf ('i', now[i - 1]) + " now");
            changes.push_back ({ refOf ('i', now[i]), "place", text, after.item (now[i])->inBar });
        }
}
}

std::vector<Change> changesBetween (const SetPlan& before, const SetPlan& after)
{
    std::vector<Change> changes;
    compareAll (changes, 'i', before.items, after.items);
    compareOrder (changes, before, after);
    compareAll (changes, 'x', before.mixes, after.mixes);
    compareAll (changes, 'l', before.layers, after.layers);
    compareAll (changes, 'h', before.hits, after.hits);
    compareAll (changes, 'm', before.gestures, after.gestures);
    return changes;
}

std::string listChanges (const std::vector<Change>& changes, std::size_t most)
{
    std::string text;
    for (std::size_t i = 0; i < std::min (most, changes.size()); ++i) text += (i == 0 ? "" : "; ") + changes[i].text;
    if (changes.size() > most) text += "; and " + std::to_string (changes.size() - most) + " more";
    return text.empty() ? "nothing" : text;
}

std::vector<std::string> collisions (const std::vector<Change>& ours, const std::vector<Change>& theirs)
{
    std::vector<std::string> both;

    for (auto& a : ours)
        for (auto& b : theirs)
        {
            if (a.object != b.object || ! (a.field == b.field || a.field.empty() || b.field.empty())) continue;
            const auto name = a.object + (a.field.empty() ? "" : "." + a.field);
            if (std::find (both.begin(), both.end(), name) == both.end()) both.push_back (name);
        }

    return both;
}

//==============================================================================
std::optional<double> beatOf (const Timeline& timeline, int item, double bar)
{
    const auto* place = timeline.find (item);
    if (place == nullptr || place->path.empty()) return {};
    const auto beat = bar * 4;
    const auto& path = place->path;

    // The first time that the track gets there. Jumps have two points at one beat of the set.
    if (beat <= path.front().trackBeat) return path.front().setBeat - (path.front().trackBeat - beat);

    for (std::size_t i = 1; i < path.size(); ++i)
    {
        const auto &a = path[i - 1], &b = path[i];
        if (beat < a.trackBeat || beat > b.trackBeat || b.setBeat <= a.setBeat) continue;
        return b.trackBeat == a.trackBeat ? a.setBeat : a.setBeat + (beat - a.trackBeat) / (b.trackBeat - a.trackBeat) * (b.setBeat - a.setBeat);
    }

    return path.back().setBeat + std::max (0.0, beat - path.back().trackBeat);
}

namespace
{
/** Where in the set a change is heard, in the old plan, or nothing if it comes after everything that is planned. */
std::optional<double> beatOfChange (const Change& c, const SetPlan& before, const SetPlan& after, const Timeline& timeline)
{
    const int id = std::stoi (c.object.substr (1));

    const auto endOf = [&] (int item) -> std::optional<double>
    {
        const auto* place = timeline.find (item);
        return place != nullptr ? std::optional (place->endBeat) : std::nullopt;
    };

    if (c.object[0] == 'x')
    {
        const auto *old = before.mix (id), *now = after.mix (id);
        const auto* m = old != nullptr ? old : now;
        auto beat = beatOf (timeline, m->from, m->atBar);
        if (! beat) return beat;
        return *beat + c.fromBar * 4 + c.laterBeats;
    }

    if (c.object[0] == 'i')
    {
        if (! c.isNew && c.field != "place" && ! c.isGone)
        {
            const auto beat = beatOf (timeline, id, c.fromBar);
            return beat ? std::optional (*beat + c.laterBeats) : beat;
        }

        if (c.isGone) { const auto* place = timeline.find (id); return place != nullptr ? std::optional (place->startBeat) : std::nullopt; }

        // It is heard once the mix into it begins, or when the one before it ends.
        if (const auto* into = after.mixInto (id)) return beatOf (timeline, into->from, into->atBar);
        const auto* previous = after.before (id);
        if (previous != nullptr) return endOf (previous->id);
        return before.items.empty() ? std::nullopt : std::optional (timeline.places.empty() ? 0.0 : timeline.places.front().startBeat);
    }

    const auto over = [&] (const auto& list) { for (auto& x : list) if (x.id == id) return x.over; return 0; };
    const auto overIn = [&] (const SetPlan& plan) { return c.object[0] == 'l' ? over (plan.layers) : c.object[0] == 'h' ? over (plan.hits) : over (plan.gestures); };
    int item = overIn (before);
    if (item == 0) item = overIn (after);
    const auto beat = beatOf (timeline, item, c.fromBar);
    return beat ? std::optional (*beat + c.laterBeats) : beat;
}
}

std::vector<Late> tooLate (const SetPlan& before, const SetPlan& after, const Timeline& timeline, double fence)
{
    std::vector<Late> late;

    for (auto& c : changesBetween (before, after))
        if (const auto beat = beatOfChange (c, before, after, timeline); beat && *beat < fence - 1.0e-6)
            late.push_back ({ c.object, c.field, *beat });

    return late;
}

std::string explain (const Late& late, const SetPlan& after, const Timeline& timeline, const TrackSource& tracks, double fence)
{
    // Said in bars of the track that is playing there, which is how whoever wrote it thinks.
    const Timeline::Place* playing = nullptr;
    for (auto& p : timeline.places) if (! p.isLayer && p.startBeat <= fence && fence < p.endBeat) playing = &p;

    auto text = late.object + (late.field.empty() ? "" : "." + late.field) + " is too late: ";
    if (playing == nullptr) return text + "that part has been played";

    const auto fenceBar = playing->trackBeatAt (fence) / 4;
    text += "the fence is at bar " + printBar (std::ceil (fenceBar)) + " of " + refOf ('i', playing->id);

    const auto track = tracks.find (playing->track);
    const auto phrase = track != nullptr ? phraseFrom (*track, fenceBar) : std::nullopt;
    if (phrase && after.item (playing->id) != nullptr) text += ", and the first phrase that is free starts at " + printBar (*phrase);
    return text;
}

void shiftLateMixes (const SetPlan& before, SetPlan& after, const Timeline& timeline, const TrackSource& tracks, double fence, std::vector<std::string>& notices)
{
    for (auto& m : after.mixes)
    {
        const auto* old = before.mix (m.id);
        const auto begins = beatOf (timeline, m.from, m.atBar);
        const auto oldBegins = old != nullptr ? beatOf (timeline, old->from, old->atBar) : std::nullopt;
        if (! begins || *begins >= fence || (oldBegins && *oldBegins < fence)) continue;       // free, or already going on

        const auto* place = timeline.find (m.from);
        const auto track = tracks.find (after.item (m.from)->track);
        const auto phrase = track != nullptr ? phraseFrom (*track, place->trackBeatAt (fence) / 4) : std::nullopt;
        if (! phrase) continue;

        notices.push_back (refOf ('x', m.id) + " begins at " + printBar (*phrase) + " instead of " + printBar (m.atBar) + ", the next phrase that is free");
        m.atBar = *phrase;
    }
}
}
