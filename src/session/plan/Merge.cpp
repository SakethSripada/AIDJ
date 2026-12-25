#include "Merge.h"
#include "control/script/MixPlaces.h"
#include "plan/Styles.h"
#include <algorithm>

namespace spritz::session
{
using namespace plan;

namespace
{
/** Merges the fields of one thing and notes which collide. */
class Fields
{
public:
    Fields (std::string object, std::vector<std::string>& c) : name (std::move (object)), conflicts (c) {}

    template <class T>
    T pick (const char* field, const T& base, const T& theirs, const T& ours)
    {
        if (theirs == base || theirs == ours) return ours;
        if (ours == base) return theirs;
        conflicts.push_back (name + "." + field);
        return ours;
    }

    std::vector<Lane> pickLanes (const char* side, const std::vector<Lane>& base, const std::vector<Lane>& theirs, const std::vector<Lane>& ours)
    {
        const auto laneOf = [] (const std::vector<Lane>& lanes, const std::string& param) -> std::optional<Lane>
        {
            const auto found = std::find_if (lanes.begin(), lanes.end(), [&] (auto& l) { return l.param == param; });
            return found == lanes.end() ? std::nullopt : std::optional (*found);
        };

        std::vector<Lane> result;
        std::vector<std::string> done;

        // Theirs first where they are the only ones who changed something, so that taking back restores the order too.
        for (const auto* lanes : { ours == base ? &theirs : &ours, &theirs, &ours })
            for (const auto& lane : *lanes)
            {
                if (std::find (done.begin(), done.end(), lane.param) != done.end()) continue;
                done.push_back (lane.param);
                if (auto kept = pick ((side + lane.param).c_str(), laneOf (base, lane.param), laneOf (theirs, lane.param), laneOf (ours, lane.param)))
                    result.push_back (std::move (*kept));
            }

        return result;
    }

private:
    std::string name;
    std::vector<std::string>& conflicts;
};

Item mergeOne (Fields f, const Item& b, const Item& t, const Item& o)
{
    auto r = o;
    r.track = f.pick ("track", b.track, t.track, o.track);
    r.inBar = f.pick ("in", b.inBar, t.inBar, o.inBar);
    r.outBar = f.pick ("out", b.outBar, t.outBar, o.outBar);
    r.loops = f.pick ("loops", b.loops, t.loops, o.loops);
    r.skips = f.pick ("skips", b.skips, t.skips, o.skips);
    r.semitones = f.pick ("key", b.semitones, t.semitones, o.semitones);
    r.gainDb = f.pick ("gain", b.gainDb, t.gainDb, o.gainDb);
    r.tempoRatio = f.pick ("beats", b.tempoRatio, t.tempoRatio, o.tempoRatio);
    r.keyLock = f.pick ("keylock", b.keyLock, t.keyLock, o.keyLock);
    r.lanes = f.pickLanes ("", b.lanes, t.lanes, o.lanes);
    if (o.isAutomatic == b.isAutomatic) r.isAutomatic = t.isAutomatic;
    if (o.author == b.author) r.author = t.author;
    if (o.why == b.why) r.why = t.why;
    return r;
}

Mix mergeOne (Fields f, const Mix& b, const Mix& t, const Mix& o)
{
    auto r = o;
    r.from = f.pick ("from", b.from, t.from, o.from);
    r.to = f.pick ("to", b.to, t.to, o.to);
    r.atBar = f.pick ("at", b.atBar, t.atBar, o.atBar);
    r.inBar = f.pick ("in", b.inBar, t.inBar, o.inBar);
    r.bars = f.pick ("len", b.bars, t.bars, o.bars);
    r.switchBar = f.pick ("switch", b.switchBar, t.switchBar, o.switchBar);
    r.style = f.pick ("style", b.style, t.style, o.style);
    r.outLanes = f.pickLanes ("out.", b.outLanes, t.outLanes, o.outLanes);
    r.inLanes = f.pickLanes ("in.", b.inLanes, t.inLanes, o.inLanes);
    r.tempo = f.pick ("tempo", b.tempo, t.tempo, o.tempo);
    r.intended = f.pick ("intended", b.intended, t.intended, o.intended);
    if (o.author == b.author) r.author = t.author;
    if (o.why == b.why) r.why = t.why;
    return r;
}

Layer mergeOne (Fields f, const Layer& b, const Layer& t, const Layer& o)   { return f.pick ("layer", b, t, o); }
Hit mergeOne (Fields f, const Hit& b, const Hit& t, const Hit& o)           { return f.pick ("hit", b, t, o); }
Gesture mergeOne (Fields f, const Gesture& b, const Gesture& t, const Gesture& o)   { return f.pick ("move", b, t, o); }

template <class Thing>
const Thing* withId (const std::vector<Thing>& list, int id)
{
    const auto found = std::find_if (list.begin(), list.end(), [id] (auto& x) { return x.id == id; });
    return found == list.end() ? nullptr : &*found;
}

template <class Thing>
std::vector<Thing> mergeAll (char letter, const std::vector<Thing>& base, const std::vector<Thing>& theirs, const std::vector<Thing>& ours,
                             const std::set<std::string>& untouched, std::vector<std::string>& conflicts)
{
    std::vector<Thing> result;

    for (const auto& o : ours)
    {
        const auto name = letter + std::to_string (o.id);
        const auto *b = withId (base, o.id), *t = withId (theirs, o.id);
        if (untouched.count (name) > 0 || (b == nullptr && t == nullptr))   result.push_back (o);
        else if (t == nullptr)
        {
            // They took it away. If we have changed it in the meantime, somebody still wants it.
            if (! (o == *b)) { conflicts.push_back (name); result.push_back (o); }
        }
        else result.push_back (mergeOne (Fields (name, conflicts), b != nullptr ? *b : o, *t, o));
    }

    for (std::size_t i = 0; i < theirs.size(); ++i)
    {
        const auto& t = theirs[i];
        const auto name = letter + std::to_string (t.id);
        if (withId (ours, t.id) != nullptr || untouched.count (name) > 0) continue;
        if (const auto* b = withId (base, t.id))
        {
            if (! (*b == t)) conflicts.push_back (name);
            continue;
        }

        // Behind the nearest one before it that is still there.
        auto place = result.begin();
        for (auto before = i; before > 0; --before)
        {
            const auto there = std::find_if (result.begin(), result.end(), [&] (auto& x) { return x.id == theirs[before - 1].id; });
            if (there == result.end()) continue;
            place = there + 1;
            break;
        }
        result.insert (place, t);
    }

    return result;
}

std::vector<int> orderOf (const std::vector<Item>& items, const std::vector<Item>& inBoth)
{
    std::vector<int> ids;
    for (const auto& i : items) if (withId (inBoth, i.id) != nullptr) ids.push_back (i.id);
    return ids;
}

/** If they moved items around and we didn't, theirs is the order. */
void mergeOrder (Merged& m, const SetPlan& base, const SetPlan& theirs, const SetPlan& ours, const std::set<std::string>& untouched)
{
    if (orderOf (base.items, theirs.items) == orderOf (theirs.items, base.items)) return;

    if (orderOf (ours.items, base.items) != orderOf (base.items, ours.items))
    {
        if (orderOf (ours.items, theirs.items) != orderOf (theirs.items, ours.items)) m.conflicts.push_back ("the order of items");
        return;
    }

    for (const auto& i : theirs.items) if (untouched.count ("i" + std::to_string (i.id)) > 0) return;

    std::vector<Item> sorted;
    for (const auto& t : theirs.items) if (const auto* item = withId (m.plan.items, t.id)) sorted.push_back (*item);

    // What only we have stays behind the one that it was behind.
    for (std::size_t i = 0; i < m.plan.items.size(); ++i)
    {
        const auto& item = m.plan.items[i];
        if (withId (theirs.items, item.id) != nullptr) continue;
        auto place = sorted.begin();
        if (i > 0) place = std::find_if (sorted.begin(), sorted.end(), [&] (auto& x) { return x.id == m.plan.items[i - 1].id; }) + 1;
        sorted.insert (place, item);
    }

    m.plan.items = std::move (sorted);
}
}

Merged merge (const SetPlan& base, const SetPlan& theirs, const SetPlan& ours, const std::set<std::string>& untouched)
{
    Merged m;
    Fields whole ("the set", m.conflicts);
    m.plan.startBpm = whole.pick ("tempo", base.startBpm, theirs.startBpm, ours.startBpm);
    m.plan.goal = whole.pick ("goal", base.goal, theirs.goal, ours.goal);
    m.plan.nextId = std::max ({ base.nextId, theirs.nextId, ours.nextId });

    m.plan.items = mergeAll ('i', base.items, theirs.items, ours.items, untouched, m.conflicts);
    mergeOrder (m, base, theirs, ours, untouched);
    m.plan.mixes = mergeAll ('x', base.mixes, theirs.mixes, ours.mixes, untouched, m.conflicts);
    m.plan.layers = mergeAll ('l', base.layers, theirs.layers, ours.layers, untouched, m.conflicts);
    m.plan.hits = mergeAll ('h', base.hits, theirs.hits, ours.hits, untouched, m.conflicts);
    m.plan.gestures = mergeAll ('m', base.gestures, theirs.gestures, ours.gestures, untouched, m.conflicts);
    return m;
}

void tidy (SetPlan& plan, const TrackSource& tracks)
{
    std::erase_if (plan.layers, [&] (auto& l) { return plan.item (l.over) == nullptr; });
    std::erase_if (plan.hits, [&] (auto& h) { return plan.item (h.over) == nullptr; });
    std::erase_if (plan.gestures, [&] (auto& g) { return plan.item (g.over) == nullptr; });
    std::erase_if (plan.mixes, [&] (auto& m) { const auto* next = plan.after (m.from); return next == nullptr || next->id != m.to; });

    for (std::size_t i = 0; i + 1 < plan.items.size(); ++i)
    {
        if (plan.mixOutOf (plan.items[i].id) != nullptr) continue;
        auto made = control::makeMix (plan, plan.items[i], plan.items[i + 1], tracks);
        made.id = plan.nextId++;
        made.author = plan.items[i + 1].author;
        // A mix without lanes still joins two tracks, so a style that doesn't suit them is no reason to stop.
        if (! applyStyle (made, plan, tracks)) made.style.clear();

        const auto before = std::find_if (plan.mixes.begin(), plan.mixes.end(), [&] (auto& m) { return m.to == made.from; });
        plan.mixes.insert (before == plan.mixes.end() ? (i == 0 ? plan.mixes.begin() : before) : before + 1, std::move (made));
    }
}

bool areSame (const SetPlan& a, const SetPlan& b)
{
    auto other = b;
    other.nextId = a.nextId;
    return a == other;
}
}
