#include "PlanEditor.h"
#include "base/Text.h"
#include "control/script/Foreign.h"
#include "control/script/MixPlaces.h"
#include "control/script/Values.h"
#include "plan/Moves.h"
#include "plan/Notation.h"
#include "plan/Styles.h"
#include <algorithm>
#include <cmath>

/** What each command of a script does to the plan. */
namespace spritz::control
{
using namespace plan;

namespace
{
Error named (const char* argument, const Error& e)  { return { std::string (argument) + ": " + e.message }; }

/** Reads an argument if it was given. The value stays as it is if not. */
template <class T, class Read>
Status take (const std::string* text, const char* name, T& value, Read read)
{
    if (text == nullptr) return Ok {};
    const auto result = read (*text);
    if (! result) return named (name, result.error());
    value = (T) *result;
    return Ok {};
}

std::string stylesList()
{
    std::string text;
    for (auto& s : styles()) text += (text.empty() ? "" : ", ") + std::string (s.name);
    return text;
}
}

Result<std::string> PlanEditor::add (Arguments& a)
{
    const auto* text = a.next ("track");
    if (text == nullptr) return Error { "add needs a track, as in add(t812)" };
    const auto track = trackAt (*text);
    if (! track) return track.error();
    const auto bars = barsOf (**track);

    Item wanted;
    int after = 0;
    if (const auto* t = a.named ("after"))
    {
        const auto item = itemAt (*t);
        if (! item) return named ("after", item.error());
        after = (*item)->id;
    }

    if (auto s = take (a.named ("in"), "in", wanted.inBar, [&] (auto& t) { return readBar (t, bars); }); ! s) return s.error();
    if (auto s = take (a.named ("out"), "out", wanted.outBar, [&] (auto& t) { return readBar (t, bars + 1); }); ! s) return s.error();
    if (auto s = take (a.named ("key"), "key", wanted.semitones, [] (auto& t) { return readWhole (t, -6, 6); }); ! s) return s.error();
    if (auto s = take (a.named ("gain"), "gain", wanted.gainDb, readDecibels); ! s) return s.error();
    if (auto s = take (a.named ("beats"), "beats", wanted.tempoRatio, readTempoRatio); ! s) return s.error();
    if (wanted.outBar > 0 && wanted.outBar <= wanted.inBar) return Error { "out has to be after in" };

    const auto id = insertItem (**track, after);
    auto& item = *edited.item (id);
    item.inBar = wanted.inBar;
    item.outBar = wanted.outBar;
    item.semitones = wanted.semitones;
    item.gainDb = wanted.gainDb;
    item.tempoRatio = wanted.tempoRatio;
    return control::refOf ('i', id);
}

Result<Mix*> PlanEditor::connect (int from, int to)
{
    const auto* next = edited.after (from);
    if (next == nullptr || next->id != to)
        return Error { control::refOf ('i', to) + " doesn't come right after " + control::refOf ('i', from)
                       + (next != nullptr ? ", " + control::refOf ('i', next->id) + " does" : ", which is the last") + ". Use move, or add(..., after="
                       + control::refOf ('i', from) + "), first" };

    for (auto& m : edited.mixes)
        if (m.from == from) return &m;

    // A mix that led somewhere else ends with the neighbor it was made for.
    std::erase_if (edited.mixes, [&] (auto& m) { return m.from == from || m.to == to; });
    auto made = makeMix (edited, *edited.item (from), *edited.item (to), tracks);
    made.id = newId();
    edited.mixes.push_back (std::move (made));
    return &edited.mixes.back();
}

Result<std::string> PlanEditor::mix (Arguments& a)
{
    const auto *fromText = a.next ("from"), *toText = a.next ("to");
    if (fromText == nullptr || toText == nullptr) return Error { "mix needs two items, as in mix(i7, i8, at=97)" };

    const auto from = itemAt (*fromText);
    if (! from) return from.error();
    const int fromId = (*from)->id;
    int toId = 0;

    // suggest answers with tracks that aren't in the plan yet.
    if (const auto ref = refOf (*toText); ref && refNumber (*ref, 't') != 0)
    {
        const auto track = trackAt (*ref);
        if (! track) return track.error();
        const auto* next = edited.after (fromId);
        toId = next != nullptr && next->track == (*track)->id ? next->id : insertItem (**track, fromId);
    }
    else
    {
        const auto to = itemAt (*toText);
        if (! to) return to.error();
        toId = (*to)->id;
    }

    const auto connected = connect (fromId, toId);
    if (! connected) return connected.error();
    const auto &one = *edited.item (fromId), &other = *edited.item (toId);
    const auto a1 = tracks.find (one.track), b1 = tracks.find (other.track);
    if (a1 == nullptr || b1 == nullptr) return Error { "a track of this mix is no longer in the library" };

    // Everything that isn't given is worked out afresh, so that the same line always means the same mix.
    const int id = (*connected)->id;
    std::erase_if (edited.mixes, [id] (auto& m) { return m.id == id; });
    auto m = makeMix (edited, one, other, tracks);
    m.id = id;
    m.author = author;
    m.why = why;

    if (const auto* text = a.named ("style"))
    {
        const auto* style = findStyle (*text);
        if (style == nullptr) return Error { "no style " + shown (*text) + "; there are " + stylesList() };
        m.style = style->name;
        m.bars = style->usualBars;
    }

    const auto* at = a.named ("at");
    const auto* style = findStyle (m.style);
    const auto shortest = style != nullptr ? style->shortestBars : 0;
    if (auto s = take (a.named ("in"), "in", m.inBar, [&] (auto& t) { return readBar (t, barsOf (*b1)); }); ! s) return s.error();
    if (auto s = take (a.named ("len"), "len", m.bars, [&] (auto& t) { return readBars (t, shortest, 128); }); ! s) return s.error();

    m.switchBar = std::round (m.bars * (style != nullptr ? style->switchAt : 0.5));
    if (auto s = take (a.named ("switch"), "switch", m.switchBar, [&] (auto& t) { return readBar (t, m.bars + 1); }); ! s) return s.error();

    // What is heard as the start of a phrase is the change, which in a long mix is one as well.
    const auto* into = edited.mixInto (fromId);
    const auto begun = one.inBar + (into != nullptr ? into->bars : 0);
    m.atBar = startForPhrase (*a1, mixOutBar (one, *a1, m.bars, begun), m.switchBar, begun, endBarOf (one, *a1) - m.bars);
    if (auto s = take (at, "at", m.atBar, [&] (auto& t) { return readBar (t, barsOf (*a1)); }); ! s) return s.error();
    if (a.named ("in") == nullptr) m.inBar = startForPhrase (*b1, m.inBar, m.switchBar, 0, barsOf (*b1) - m.bars);

    edited.item (toId)->inBar = m.inBar;
    edited.item (toId)->isAutomatic = false;
    touchedMixes.insert (id);
    edited.mixes.push_back (std::move (m));
    lastMix = id;
    return control::refOf ('x', id);
}

Status PlanEditor::runMixLine (const Statement& s)
{
    // The number in front is for the reader. What counts is which two items it connects.
    Arguments arguments (s);
    const auto made = mix (arguments);
    if (! made) return made.error();
    if (! s.object.empty() && s.object != *made)
        notes.push_back ("the mix that was written as " + s.object + " is " + *made);
    return arguments.finish ("a mix", "x7 i7@97 > i8@1 len=32 switch=17 style='bass swap'");
}

Result<std::string> PlanEditor::replace (Arguments& a)
{
    const auto *what = a.next ("item"), *by = a.next ("track");
    if (what == nullptr || by == nullptr) return Error { "replace needs an item and a track, as in replace(i9, t90)" };
    const auto found = itemAt (*what);
    if (! found) return found.error();
    const auto track = trackAt (*by);
    if (! track) return track.error();
    const auto bars = barsOf (**track);

    Item fresh;
    if (auto s = take (a.named ("in"), "in", fresh.inBar, [&] (auto& t) { return readBar (t, bars); }); ! s) return s.error();
    if (auto s = take (a.named ("out"), "out", fresh.outBar, [&] (auto& t) { return readBar (t, bars + 1); }); ! s) return s.error();
    if (fresh.outBar > 0 && fresh.outBar <= fresh.inBar) return Error { "out has to be after in" };

    // Loops, lanes and shifts were for the old track.
    auto& item = **found;
    fresh.id = item.id;
    fresh.track = (*track)->id;
    fresh.author = author;
    fresh.why = why;
    item = fresh;
    std::erase_if (edited.layers, [&] (auto& l) { return l.over == item.id; });
    std::erase_if (edited.hits, [&] (auto& h) { return h.over == item.id; });
    std::erase_if (edited.gestures, [&] (auto& g) { return g.over == item.id; });

    for (auto& m : edited.mixes)
    {
        if (m.from != item.id && m.to != item.id) continue;
        touchedMixes.insert (m.id);

        if (m.to == item.id)
        {
            m.inBar = item.inBar;
            m.inLanes.clear();
            continue;
        }

        const auto fresher = makeMix (edited, item, *edited.item (m.to), tracks);
        m.bars = std::min (m.bars, endBarOf (item, **track) - item.inBar);
        m.switchBar = std::min (m.switchBar, m.bars);
        m.atBar = fresher.bars == m.bars ? fresher.atBar : mixOutBar (item, **track, m.bars, item.inBar);
        m.outLanes.clear();
        notes.push_back (control::refOf ('x', m.id) + " now leaves " + control::refOf ('i', item.id) + " at bar " + printBars (m.atBar + 1));
    }

    return control::refOf ('i', item.id);
}

Result<std::string> PlanEditor::move (Arguments& a)
{
    const auto* what = a.next ("item");
    const auto *after = a.named ("after"), *before = a.named ("before");
    if (what == nullptr || (after == nullptr) == (before == nullptr)) return Error { "move needs an item and its new place, as in move(i9, after=i7) or move(i9, before=i7)" };

    const auto found = itemAt (*what);
    if (! found) return found.error();
    const auto next = itemAt (after != nullptr ? *after : *before);
    if (! next) return next.error();
    const auto item = **found;
    const int place = (*next)->id;
    if (place == item.id) return Error { "an item can't stand next to itself" };

    std::erase_if (edited.items, [&] (auto& i) { return i.id == item.id; });
    auto position = std::find_if (edited.items.begin(), edited.items.end(), [&] (auto& i) { return i.id == place; });
    edited.items.insert (after != nullptr ? position + 1 : position, item);
    return control::refOf ('i', item.id);
}

Result<std::string> PlanEditor::remove (Arguments& a)
{
    const auto* what = a.next ("item");
    if (what == nullptr) return Error { "remove needs something, as in remove(i9)" };

    if (*what == "auto")
    {
        std::vector<int> ids;
        for (auto& i : edited.items) if (i.isAutomatic) ids.push_back (i.id);
        for (const int id : ids) removeItem (id);
        if (ids.empty()) notes.push_back ("the autopilot has nothing in the plan");
        return std::string();
    }

    const auto ref = refOf (*what);
    if (! ref) return ref.error();

    if (const auto id = (int) refNumber (*ref, 'l'); id != 0 && std::erase_if (edited.layers, [id] (auto& l) { return l.id == id; }) > 0) return *ref;
    if (const auto id = (int) refNumber (*ref, 'h'); id != 0 && std::erase_if (edited.hits, [id] (auto& h) { return h.id == id; }) > 0) return *ref;
    if (const auto id = (int) refNumber (*ref, 'm'); id != 0 && std::erase_if (edited.gestures, [id] (auto& g) { return g.id == id; }) > 0) return *ref;
    if (refNumber (*ref, 'x') != 0) return Error { "two neighbors always have a mix. Make " + *ref + " a cut with " + *ref + ".style = 'cut', or remove an item" };

    const auto item = itemAt (*ref);
    if (! item) return item.error();
    removeItem ((*item)->id);
    return *ref;
}

Result<std::string> PlanEditor::layer (Arguments& a)
{
    const auto *text = a.next ("track"), *over = a.named ("over"), *at = a.named ("at");
    if (text == nullptr || over == nullptr || at == nullptr) return Error { "layer needs a track and its place, as in layer(t5, over=i7, at=33, len=16, stems='vocals')" };
    const auto track = trackAt (*text);
    if (! track) return track.error();
    const auto item = itemAt (*over);
    if (! item) return named ("over", item.error());
    const auto below = tracks.find ((*item)->track);

    Layer l;
    l.over = (*item)->id;
    l.track = (*track)->id;
    l.author = author;
    l.why = why;
    if (auto s = take (at, "at", l.atBar, [&] (auto& t) { return readBar (t, below != nullptr ? barsOf (*below) : 0); }); ! s) return s.error();
    if (auto s = take (a.named ("in"), "in", l.inBar, [&] (auto& t) { return readBar (t, barsOf (**track)); }); ! s) return s.error();
    if (auto s = take (a.named ("len"), "len", l.bars, [] (auto& t) { return readBars (t, 0.25, 256); }); ! s) return s.error();
    if (auto s = take (a.named ("stems"), "stems", l.stems, readStems); ! s) return s.error();
    if (auto s = take (a.named ("key"), "key", l.semitones, [] (auto& t) { return readWhole (t, -6, 6); }); ! s) return s.error();
    if (auto s = take (a.named ("gain"), "gain", l.gainDb, readDecibels); ! s) return s.error();
    if (auto s = take (a.named ("beats"), "beats", l.tempoRatio, readTempoRatio); ! s) return s.error();
    if (l.stems != allStems && ! (*track)->hasStems)
        return Error { control::refOf ('t', l.track) + " has no stems yet; run jobs stems(" + control::refOf ('t', l.track) + ") first" };

    l.id = newId();
    edited.layers.push_back (std::move (l));
    return control::refOf ('l', edited.layers.back().id);
}

Result<std::string> PlanEditor::hit (Arguments& a)
{
    const auto *sample = a.next ("sample"), *over = a.named ("over"), *at = a.named ("at");
    if (sample == nullptr || over == nullptr || at == nullptr) return Error { "hit needs a sample and its place, as in hit('impact', over=i7, at=65)" };
    const auto item = itemAt (*over);
    if (! item) return named ("over", item.error());

    Hit h;
    h.over = (*item)->id;
    h.sample = shortened (*sample, 60);
    h.author = author;
    if (auto s = take (at, "at", h.atBar, [] (auto& t) { return readBar (t); }); ! s) return s.error();
    if (auto s = take (a.named ("gain"), "gain", h.gainDb, readDecibels); ! s) return s.error();
    if (auto s = take (a.named ("ends"), "ends", h.endsThere, readSwitch); ! s) return s.error();

    h.id = newId();
    edited.hits.push_back (std::move (h));
    return control::refOf ('h', edited.hits.back().id);
}

Status PlanEditor::check (const Gesture& g) const
{
    const auto* item = edited.item (g.over);
    const auto* move = findMove (g.move);
    if (item == nullptr || move == nullptr) return Ok {};
    const auto track = tracks.find (item->track);

    if (move->needsStems && track != nullptr && ! track->hasStems)
        return Error { "'" + g.move + "' needs stems, and " + control::refOf ('t', track->id) + " has none yet; run jobs stems(" + control::refOf ('t', track->id) + ") first" };
    if (! barsAfterEntry (*item, g.atBar)) return Error { control::refOf ('i', item->id) + " doesn't play bar " + printBar (g.atBar) + "; it comes in at " + printBar (item->inBar) };
    return Ok {};
}

Result<std::string> PlanEditor::perform (Arguments& a)
{
    const auto *text = a.next ("move"), *over = a.named ("over"), *at = a.named ("at"), *to = a.named ("to");
    if (text == nullptr || over == nullptr || (at == nullptr) == (to == nullptr))
        return Error { "perform needs a move and its place, as in perform('scratch', over=i7, at=33) or perform('roll build', over=i7, to=65)" };

    const auto* move = findMove (*text);
    if (move == nullptr)
    {
        std::vector<std::string> names;
        for (auto& m : moves()) names.emplace_back (m.name);
        const auto nearest = nearestWord (*text, names);
        std::string all;
        for (auto& n : names) all += (all.empty() ? "" : ", ") + n;
        return Error { "no move " + shown (*text) + (nearest.empty() ? "; there are " + all : "; did you mean '" + nearest + "'? help('moves') lists them") };
    }

    const auto item = itemAt (*over);
    if (! item) return named ("over", item.error());
    const auto track = tracks.find ((*item)->track);
    const auto bars = track != nullptr ? barsOf (*track) : 0;

    Gesture g;
    g.over = (*item)->id;
    g.move = move->name;
    g.bars = move->usualBars;
    g.author = author;
    if (auto s = take (a.named ("len"), "len", g.bars, [move] (auto& t) { return readBars (t, move->shortestBars, move->longestBars); }); ! s) return s.error();
    if (auto s = take (at != nullptr ? at : to, at != nullptr ? "at" : "to", g.atBar, [&] (auto& t) { return readBar (t, at != nullptr ? bars : bars + 1); }); ! s) return s.error();
    if (to != nullptr) g.atBar -= g.bars * (*item)->tempoRatio;
    if (g.atBar < 0) return Error { "to: there aren't " + printBars (g.bars) + " bars before " + shown (*to) + "; give a shorter len" };
    if (auto s = take (a.named ("amount"), "amount", g.amount, readAmount); ! s) return s.error();
    if (auto s = take (a.named ("notes"), "notes", g.notes, readNotes); ! s) return s.error();
    if (const auto fits = check (g); ! fits) return fits.error();

    if (const auto left = barsUntilMixDecides (edited, g))
        notes.push_back ("'" + g.move + "' is cut off after " + printBars (*left) + " of its " + printBars (g.bars) + " bars, because a mix begins or ends there");
    std::erase_if (edited.gestures, [&] (auto& old) { return old.over == g.over && old.move == g.move && std::abs (old.atBar - g.atBar) < 1.0e-6; });
    g.id = newId();
    edited.gestures.push_back (std::move (g));
    return control::refOf ('m', edited.gestures.back().id);
}

//==============================================================================
Result<std::string> PlanEditor::loop (std::string_view object, Arguments& a)
{
    const auto item = itemAt (object);
    if (! item) return item.error();
    const auto track = tracks.find ((*item)->track);
    const auto* at = a.next ("at");
    if (at == nullptr) return Error { "loop needs a bar, as in i9.loop(33, len=4, times=2)" };

    Loop l;
    if (auto s = take (at, "at", l.bar, [&] (auto& t) { return readBar (t, track != nullptr ? barsOf (*track) : 0); }); ! s) return s.error();
    if (auto s = take (a.named ("len"), "len", l.bars, [] (auto& t) { return readBars (t, 1.0 / 16, 64); }); ! s) return s.error();
    if (auto s = take (a.named ("times"), "times", l.times, [] (auto& t) { return readWhole (t, 1, 64); }); ! s) return s.error();

    auto& loops = (*item)->loops;
    std::erase_if (loops, [&] (auto& other) { return std::abs (other.bar - l.bar) < 1.0e-6; });
    for (auto& other : loops)
        if (l.bar < other.bar + other.bars && other.bar < l.bar + l.bars)
            return Error { "it would cross the loop at bar " + printBar (other.bar) + "; take that away first with " + std::string (object) + ".unloop(" + printBar (other.bar) + ")" };

    loops.insert (std::upper_bound (loops.begin(), loops.end(), l, [] (auto& x, auto& y) { return x.bar < y.bar; }), l);
    return control::refOf ('i', (*item)->id);
}

Result<std::string> PlanEditor::skip (std::string_view object, Arguments& a)
{
    const auto item = itemAt (object);
    if (! item) return item.error();
    const auto track = tracks.find ((*item)->track);
    const auto bars = track != nullptr ? barsOf (*track) : 0;
    const auto *at = a.next ("at"), *to = a.named ("to");
    if (at == nullptr || to == nullptr) return Error { "skip needs two bars, as in i9.skip(41, to=57)" };

    Skip s;
    if (auto r = take (at, "at", s.fromBar, [&] (auto& t) { return readBar (t, bars); }); ! r) return r.error();
    if (auto r = take (to, "to", s.toBar, [&] (auto& t) { return readBar (t, bars); }); ! r) return r.error();
    if (s.fromBar == s.toBar) return Error { "a skip has to lead somewhere else" };

    auto& skips = (*item)->skips;
    std::erase_if (skips, [&] (auto& other) { return std::abs (other.fromBar - s.fromBar) < 1.0e-6; });
    skips.push_back (s);
    return control::refOf ('i', (*item)->id);
}

Result<std::string> PlanEditor::unloop (std::string_view object, Arguments& a)
{
    const auto item = itemAt (object);
    if (! item) return item.error();
    const auto* at = a.next ("at");
    const auto bar = at != nullptr ? readBar (*at) : Error { "unloop needs the bar of the loop, as in i9.unloop(33)" };
    if (! bar) return bar.error();
    if (std::erase_if ((*item)->loops, [&] (auto& l) { return std::abs (l.bar - *bar) < 1.0e-6; }) == 0)
        return Error { std::string (object) + " has no loop at bar " + shown (*at) };
    return control::refOf ('i', (*item)->id);
}

Result<std::string> PlanEditor::unskip (std::string_view object, Arguments& a)
{
    const auto item = itemAt (object);
    if (! item) return item.error();
    const auto* at = a.next ("at");
    const auto bar = at != nullptr ? readBar (*at) : Error { "unskip needs the bar it leaves, as in i9.unskip(41)" };
    if (! bar) return bar.error();
    if (std::erase_if ((*item)->skips, [&] (auto& s) { return std::abs (s.fromBar - *bar) < 1.0e-6; }) == 0)
        return Error { std::string (object) + " doesn't skip at bar " + shown (*at) };
    return control::refOf ('i', (*item)->id);
}
}
