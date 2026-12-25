#include "PlanEditor.h"
#include "base/Text.h"
#include "control/script/Foreign.h"
#include "control/script/MixPlaces.h"
#include "control/script/Values.h"
#include "dsp/core/Numbers.h"
#include "plan/Moves.h"
#include "plan/Notation.h"
#include "plan/Styles.h"
#include <algorithm>
#include <cmath>

/** Assignments: i9.gain = -1, x7.at = 105, x7.out.bass = 0 17:off. */
namespace spritz::control
{
using namespace plan;

namespace
{
/** Sets a value, or adds to it with += and -=. `read` checks the result as if it had been written out. */
template <class T, class Read, class Print>
Status change (T& value, const Statement& s, Read read, Print print)
{
    auto text = s.value;

    if constexpr (! std::is_arithmetic_v<T>) { if (s.operation != '=') return Error { s.name + " can only be written as a whole" }; }
    else if (s.operation != '=')
    {
        auto rest = dsp::trimmed (text);
        const auto by = dsp::takeNumber (rest);
        if (! by) return Error { shown (text) + " isn't a number, so it can't be added" };
        text = print ((double) value + (s.operation == '+' ? *by : -*by));
    }

    const auto result = read (text);
    if (! result) return Error { s.name + ": " + result.error().message };
    value = (T) *result;
    return Ok {};
}

std::string plainNumber (double v)      { return dsp::printNumber (v, 6); }

Status noProperty (const Statement& s, const char* kind, const std::vector<std::string>& names)
{
    const auto nearest = nearestWord (s.name, names);
    std::string all;
    for (auto& n : names) all += (all.empty() ? "" : " ") + n;
    return Error { std::string (kind) + " has no " + shown (s.name) + (nearest.empty() ? "; it has " + all : "; did you mean " + nearest + "?") };
}

/** Whether a lane goes back to what it would be if nobody had written it: to its style, or at its usual value. */
bool givesBack (const Statement& s)      { return s.operation == '=' && (s.value == "style" || s.value == "auto" || s.value == "none"); }

/** Puts a lane in place of the one with its name, or takes that away. */
Status setLane (std::vector<Lane>& lanes, std::string_view name, const Statement& s)
{
    if (s.operation != '=') return Error { "a lane can only be written as a whole, as in " + s.name + " = 0 17:off" };

    if (givesBack (s))
    {
        if (findLaneInfo (name) == nullptr) return parseLane (name, "0").error();
        const auto printed = printedLaneName (name);
        std::erase_if (lanes, [&] (auto& l) { return printedLaneName (l.param) == printed; });
        return Ok {};
    }

    auto lane = parseLane (name, s.value);
    if (! lane) return Error { lane.error().message };
    const auto place = std::find_if (lanes.begin(), lanes.end(), [&] (auto& l) { return printedLaneName (l.param) == printedLaneName (lane->param); });
    if (place == lanes.end()) lanes.push_back (std::move (*lane));
    else                      *place = std::move (*lane);
    return Ok {};
}

bool isStem (std::string_view name)
{
    const auto printed = printedLaneName (name);
    return std::find (stemNames.begin(), stemNames.end(), printed) != stemNames.end();
}

/** Without stems a stem's lane would do nothing, so it is refused rather than passed over. */
Status needStems (std::string_view lane, const TrackRef& track, const std::string& prefix)
{
    if (track == nullptr || track->hasStems || ! isStem (lane)) return Ok {};
    const auto printed = printedLaneName (lane);
    const auto* instead = printed == "bass" || printed == "drums" ? "low" : "mid";
    const auto ref = refOf ('t', track->id);
    return Error { ref + " has no stems; use " + prefix + instead + ", or run jobs stems(" + ref + ") first" };
}
}

Status PlanEditor::setItem (Item& item, const Statement& s)
{
    const auto track = tracks.find (item.track);
    const auto bars = track != nullptr ? barsOf (*track) : 0;
    item.isAutomatic = false;

    const auto touchNeighbors = [&] { for (auto& m : edited.mixes) if (m.from == item.id || m.to == item.id) touchedMixes.insert (m.id); };

    if (s.name == "in")
    {
        if (auto r = change (item.inBar, s, [&] (auto& t) { return readBar (t, bars); }, [] (double v) { return printBar (v); }); ! r) return r;
        for (auto& m : edited.mixes) if (m.to == item.id) m.inBar = item.inBar;
        touchNeighbors();
        return Ok {};
    }

    if (s.name == "out")
    {
        if (auto r = change (item.outBar, s, [&] (auto& t) { return readBar (t, bars + 1); }, [] (double v) { return printBar (v); }); ! r) return r;
        if (item.outBar <= item.inBar) return Error { "out has to be after in, which is bar " + printBar (item.inBar) };
        return Ok {};
    }

    if (s.name == "key")        { touchNeighbors(); return change (item.semitones, s, [] (auto& t) { return readWhole (t, -6, 6); }, plainNumber); }
    if (s.name == "gain")       return change (item.gainDb, s, readDecibels, plainNumber);
    if (s.name == "beats")      { touchNeighbors(); return change (item.tempoRatio, s, readTempoRatio, plainNumber); }
    if (s.name == "keylock")    return change (item.keyLock, s, readSwitch, plainNumber);
    if (s.name == "why")        { item.why = shortened (s.value, 300); return Ok {}; }
    if (s.name == "track")      return Error { "use replace(" + control::refOf ('i', item.id) + ", " + shortened (s.value, 20) + ") for another track" };

    if (findLaneInfo (s.name) == nullptr)
        return noProperty (s, "an item", { "in", "out", "key", "gain", "beats", "keylock", "why", "vol", "drums", "bass", "melody", "vocals", "low", "mid", "high", "filter", "echo", "reverb" });
    if (auto r = needStems (s.name, track, control::refOf ('i', item.id) + "."); ! r) return r;
    return setLane (item.lanes, s.name, s);
}

Status PlanEditor::setMix (Mix& m, const Statement& s)
{
    const auto *from = edited.item (m.from), *to = edited.item (m.to);
    const auto a = from != nullptr ? tracks.find (from->track) : nullptr;
    const auto b = to != nullptr ? tracks.find (to->track) : nullptr;
    const auto barPrinter = [] (double v) { return printBar (v); };

    touchedMixes.insert (m.id);
    lastMix = m.id;
    m.author = author;
    if (! why.empty()) m.why = why;

    if (s.name.starts_with ("in.") || s.name.starts_with ("out."))
    {
        const bool isOut = s.name.front() == 'o';
        const auto lane = std::string_view (s.name).substr (isOut ? 4 : 3);
        if (auto r = needStems (lane, isOut ? a : b, control::refOf ('x', m.id) + (isOut ? ".out." : ".in.")); ! r) return r;
        return setLane (isOut ? m.outLanes : m.inLanes, lane, s);
    }

    if (s.name == "tempo")
    {
        if (givesBack (s)) { m.tempo.reset(); return Ok {}; }
        const auto lane = parseLane ("tempo", s.value);
        if (! lane) return lane.error();
        m.tempo = lane->curve;
        return Ok {};
    }

    if (s.name == "at")         return change (m.atBar, s, [&] (auto& t) { return readBar (t, a != nullptr ? barsOf (*a) : 0); }, barPrinter);
    if (s.name == "switch")     return change (m.switchBar, s, [&] (auto& t) { return readBar (t, m.bars + 1); }, barPrinter);

    if (s.name == "in")
    {
        if (auto r = change (m.inBar, s, [&] (auto& t) { return readBar (t, b != nullptr ? barsOf (*b) : 0); }, barPrinter); ! r) return r;
        if (auto* item = edited.item (m.to)) item->inBar = m.inBar;
        return Ok {};
    }

    if (s.name == "len")
    {
        const auto before = m.bars;
        const auto* style = findStyle (m.style);
        if (auto r = change (m.bars, s, [&] (auto& t) { return readBars (t, style != nullptr ? style->shortestBars : 0, 128); }, plainNumber); ! r) return r;
        m.switchBar = before > 0 ? std::round (m.switchBar / before * m.bars) : std::round (m.bars * (style != nullptr ? style->switchAt : 0.5));
        return Ok {};
    }

    if (s.name == "style")
    {
        const auto isStyles = [] (auto& l) { return l.isFromStyle; };
        std::erase_if (m.outLanes, isStyles);
        std::erase_if (m.inLanes, isStyles);
        if (s.value == "none") { m.style.clear(); return Ok {}; }

        const auto* style = findStyle (s.value);
        std::string all;
        for (auto& known : styles()) all += (all.empty() ? "" : ", ") + std::string (known.name);
        if (style == nullptr) return Error { "no style " + shown (s.value) + "; there are " + all };
        m.style = style->name;
        if (m.bars < style->shortestBars || style->usualBars == 0) m.bars = style->usualBars;
        m.switchBar = std::round (m.bars * style->switchAt);
        return Ok {};
    }

    if (s.name == "intended")
    {
        m.intended.clear();
        std::string_view rest = s.value;
        while (! rest.empty())
        {
            const auto end = rest.find (',');
            if (const auto word = dsp::trimmed (rest.substr (0, end)); ! word.empty()) m.intended.push_back (shortened (word, 40));
            rest.remove_prefix (end == std::string_view::npos ? rest.size() : end + 1);
        }
        return Ok {};
    }

    if (s.name == "why") { m.why = shortened (s.value, 300); return Ok {}; }
    if (findLaneInfo (s.name) != nullptr)
        return Error { "of which track? Write " + control::refOf ('x', m.id) + ".out." + s.name + " for the one that leaves, or .in. for the one that comes" };
    return noProperty (s, "a mix", { "at", "in", "len", "switch", "style", "tempo", "intended", "why", "out.vol", "in.vol" });
}

Status PlanEditor::setLayer (Layer& l, const Statement& s)
{
    const auto track = tracks.find (l.track);
    const auto barPrinter = [] (double v) { return printBar (v); };

    if (s.name == "at")         return change (l.atBar, s, [] (auto& t) { return readBar (t); }, barPrinter);
    if (s.name == "in")         return change (l.inBar, s, [&] (auto& t) { return readBar (t, track != nullptr ? barsOf (*track) : 0); }, barPrinter);
    if (s.name == "len")        return change (l.bars, s, [] (auto& t) { return readBars (t, 0.25, 256); }, plainNumber);
    if (s.name == "key")        return change (l.semitones, s, [] (auto& t) { return readWhole (t, -6, 6); }, plainNumber);
    if (s.name == "gain")       return change (l.gainDb, s, readDecibels, plainNumber);
    if (s.name == "beats")      return change (l.tempoRatio, s, readTempoRatio, plainNumber);
    if (s.name == "why")        { l.why = shortened (s.value, 300); return Ok {}; }

    if (s.name == "stems")
    {
        if (auto r = change (l.stems, s, readStems, plainNumber); ! r) return r;
        if (l.stems != allStems && track != nullptr && ! track->hasStems) return needStems ("vocals", track, "all of it: ");
        return Ok {};
    }

    if (findLaneInfo (s.name) == nullptr)
        return noProperty (s, "a layer", { "at", "in", "len", "stems", "key", "gain", "beats", "why", "vol", "low", "mid", "high", "filter", "echo", "reverb" });
    if (auto r = needStems (s.name, track, control::refOf ('l', l.id) + "."); ! r) return r;
    return setLane (l.lanes, s.name, s);
}

Status PlanEditor::setHit (Hit& h, const Statement& s)
{
    if (s.name == "at")         return change (h.atBar, s, [] (auto& t) { return readBar (t); }, [] (double v) { return printBar (v); });
    if (s.name == "gain")       return change (h.gainDb, s, readDecibels, plainNumber);
    if (s.name == "ends")       return change (h.endsThere, s, readSwitch, plainNumber);
    return noProperty (s, "a hit", { "at", "gain", "ends" });
}

Status PlanEditor::setGesture (Gesture& g, const Statement& s)
{
    const auto* move = findMove (g.move);
    auto changed = g;
    Status done = Ok {};
    if (s.name == "at")             done = change (changed.atBar, s, [] (auto& t) { return readBar (t); }, [] (double v) { return printBar (v); });
    else if (s.name == "len")       done = change (changed.bars, s, [move] (auto& t) { return readBars (t, move != nullptr ? move->shortestBars : 0, move != nullptr ? move->longestBars : 32); }, plainNumber);
    else if (s.name == "amount")    done = change (changed.amount, s, readAmount, [] (double v) { return plainNumber (v * 100) + "%"; });
    else if (s.name == "notes")     done = change (changed.notes, s, readNotes, plainNumber);
    else return noProperty (s, "a move", { "at", "len", "amount", "notes" });

    if (done) done = check (changed);
    if (done) g = std::move (changed);
    return done;
}
}
