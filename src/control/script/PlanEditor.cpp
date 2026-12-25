#include "PlanEditor.h"
#include "base/Text.h"
#include "control/script/Foreign.h"
#include "control/script/MixPlaces.h"
#include "control/script/Values.h"
#include "plan/Notation.h"
#include "plan/Styles.h"
#include <algorithm>

namespace spritz::control
{
using namespace plan;

namespace
{
template <class List>
std::string listIds (const List& list, char letter)
{
    std::string text;
    for (auto& x : list) text += (text.empty() ? "" : " ") + refOf (letter, x.id);
    return text.empty() ? "none yet" : shortened (text, 200);
}
}

PlanEditor::PlanEditor (SetPlan p, const TrackSource& t, std::string a, std::string w)
    : edited (std::move (p)), tracks (t), author (std::move (a)), why (std::move (w)) {}

Status PlanEditor::run (const std::vector<Statement>& statements)
{
    std::vector<std::string> problems;

    for (auto& s : statements)
        if (const auto status = run (s); ! status)
        {
            if (! s.binding.empty()) lostNames.insert (s.binding);
            if (! status.error().message.empty()) problems.push_back ("line " + std::to_string (s.line) + ": " + status.error().message);
        }

    if (problems.empty())
        if (const auto status = finish(); ! status) return status;

    if (! problems.empty()) return Error { joinProblems (problems) };
    return Ok {};
}

Status PlanEditor::run (const Statement& s)
{
    if (s.kind == Statement::Kind::call)    return runCall (s);
    if (s.kind == Statement::Kind::mix)     return runMixLine (s);

    if (s.object.empty())
    {
        if (! s.name.starts_with ("in.") && ! s.name.starts_with ("out.") && s.name != "tempo")
            return Error { "whose " + shown (s.name) + "? Write i9." + shortened (s.name, 40) + " or x7." + shortened (s.name, 40) };
        if (lastMix == 0 || edited.mix (lastMix) == nullptr)
            return Error { shown (s.name) + " needs a mix: write x7." + shortened (s.name, 40) + ", or put it under a line such as x7 i7@97 > i8@1 len=32" };
        return setMix (*edited.mix (lastMix), s);
    }

    const auto ref = refOf (s.object);
    if (! ref) return ref.error();

    if (const auto id = (int) refNumber (*ref, 'i'); id != 0)
        if (auto* item = edited.item (id)) return setItem (*item, s);
    if (const auto id = (int) refNumber (*ref, 'x'); id != 0)
        if (auto* m = edited.mix (id)) return setMix (*m, s);
    if (const auto id = (int) refNumber (*ref, 'l'); id != 0)
        for (auto& l : edited.layers) if (l.id == id) return setLayer (l, s);
    if (const auto id = (int) refNumber (*ref, 'h'); id != 0)
        for (auto& h : edited.hits) if (h.id == id) return setHit (h, s);
    if (const auto id = (int) refNumber (*ref, 'm'); id != 0)
        for (auto& g : edited.gestures) if (g.id == id) return setGesture (g, s);

    return Error { "there is no " + shortened (*ref, 40) + " in the plan" };
}

namespace
{
constexpr CommandHelp commandTable[] {
    { "add", "add(t812, after=i9, in=1, out=65, key=0, gain=0, beats=normal)", "Puts a track into the set, at the end or after an item. out is where it stops if no mix follows. beats=half or double counts its beats that way" },
    { "mix", "mix(i8, i9, at=97, in=1, len=16, switch=9, style='bass swap')", "Writes the mix between two neighbors anew. at is a bar of the one that leaves, in of the one that comes, switch the bar of the mix where the new one takes over. The second can be a track such as t812, which is then added" },
    { "replace", "replace(i9, t812, in=1, out=65)", "Another track in the same place. Its loops, lanes and layers go; the mixes around it stay and find new bars" },
    { "move", "move(i9, before=i8)", "To another place in the order: before= or after=" },
    { "remove", "remove(i9)", "An item, a layer l3, a hit h2 or a move m4. remove(auto) takes away what the autopilot has added" },
    { "layer", "layer(t812, over=i8, at=33, in=1, len=16, stems='vocals', key=0, gain=-2, beats=normal)", "Another track on top, in time, for a mashup. at is a bar of the item below" },
    { "hit", "hit('impact', over=i8, at=65, gain=-3, ends=no)", "A one-shot from the sampler. ends=yes makes a riser end there instead of starting there" },
    { "perform", "perform('roll build', over=i8, to=65, len=8, amount=100%)", "What DJs do by hand: scratches, builds, chops, tape stops. help('moves') lists them. at= is the bar of the item where it begins, or to= the one where it is over, such as the drop" },
    { "loop", "i8.loop(33, len=4, times=2)", "Bars 33 to 36 play twice instead of once. Everything after comes later", true },
    { "unloop", "i8.unloop(33)", "Takes the loop at that bar away", true },
    { "skip", "i8.skip(41, to=57)", "Goes from bar 41 straight to bar 57, such as over a second verse", true },
    { "unskip", "i8.unskip(41)", "Takes the skip at that bar away", true } };
}

std::span<const CommandHelp> planCommands()     { return commandTable; }

Status PlanEditor::runCall (const Statement& s)
{
    using Command = Result<std::string> (PlanEditor::*) (Arguments&);
    using Method = Result<std::string> (PlanEditor::*) (std::string_view, Arguments&);

    static const std::map<std::string_view, Command> commands {
        { "add", &PlanEditor::add }, { "mix", &PlanEditor::mix }, { "replace", &PlanEditor::replace }, { "move", &PlanEditor::move },
        { "remove", &PlanEditor::remove }, { "layer", &PlanEditor::layer }, { "hit", &PlanEditor::hit },
        { "perform", &PlanEditor::perform } };
    static const std::map<std::string_view, Method> methods {
        { "loop", &PlanEditor::loop }, { "unloop", &PlanEditor::unloop }, { "skip", &PlanEditor::skip }, { "unskip", &PlanEditor::unskip } };

    const auto known = std::find_if (std::begin (commandTable), std::end (commandTable), [&] (auto& c) { return c.name == s.name; });

    if (known == std::end (commandTable))
    {
        const auto nearest = nearestWord (s.name, { "add", "mix", "replace", "move", "remove", "layer", "hit", "perform", "loop", "unloop", "skip", "unskip" });
        return Error { "no command " + shown (s.name) + (nearest.empty() ? "; there are add mix replace move remove layer hit perform, and i9.loop i9.skip" : "; did you mean " + nearest + "?") };
    }

    const std::string usage (known->example);
    if (known->isOfItem == s.object.empty()) return Error { s.name + (known->isOfItem ? " belongs to an item: " : " stands by itself: ") + usage };

    Arguments arguments (s);
    const auto made = known->isOfItem ? (this->*methods.at (known->name)) (s.object, arguments) : (this->*commands.at (known->name)) (arguments);
    if (! made) return made.error();
    if (const auto status = arguments.finish (s.name, usage); ! status) return status;

    if (! s.binding.empty())
    {
        if (refNumber (s.binding, s.binding.front()) != 0 && std::string_view ("itxlhm").find (s.binding.front()) != std::string_view::npos)
            return Error { shown (s.binding) + " looks like something in the plan; choose another name" };
        names[s.binding] = *made;
    }

    return Ok {};
}

//==============================================================================
Result<std::string> PlanEditor::refOf (std::string_view text) const
{
    const std::string name (text);
    if (const auto found = names.find (name); found != names.end()) return found->second;
    if (lostNames.count (name) > 0) return Error {};        // the line that should have made it says why

    for (const char letter : { 'i', 'x', 't', 'l', 'h', 'm' })
        if (refNumber (text, letter) != 0) return name;

    return Error { shown (text) + " isn't known; use refs such as i7, x7 or t812, or a name given above with a = add(...)" };
}

Result<Item*> PlanEditor::itemAt (std::string_view text)
{
    const auto ref = refOf (text);
    if (! ref) return ref.error();

    if (const auto id = refNumber (*ref, 'x'); id != 0)     return Error { shortened (*ref, 40) + " is a mix, but this needs an item such as i7" };
    if (const auto id = refNumber (*ref, 't'); id != 0)
    {
        for (auto& i : edited.items)
            if (i.track == id) return Error { shortened (*ref, 40) + " is a track; in the plan it is " + control::refOf ('i', i.id) };
        return Error { shortened (*ref, 40) + " is a track that isn't in the plan; add(" + shortened (*ref, 40) + ") first" };
    }

    if (auto* item = edited.item ((int) refNumber (*ref, 'i'))) return item;
    return Error { "there is no item " + shown (*ref) + "; there are " + listIds (edited.items, 'i') };
}

Result<Mix*> PlanEditor::mixAt (std::string_view text)
{
    const auto ref = refOf (text);
    if (! ref) return ref.error();
    if (auto* found = edited.mix ((int) refNumber (*ref, 'x'))) return found;
    return Error { "there is no mix " + shown (*ref) + "; there are " + listIds (edited.mixes, 'x') };
}

Result<TrackRef> PlanEditor::trackAt (std::string_view text) const
{
    const auto ref = refOf (text);
    if (! ref) return ref.error();

    auto id = refNumber (*ref, 't');
    if (const auto* item = edited.item ((int) refNumber (*ref, 'i')); id == 0 && item != nullptr) id = item->track;
    if (id == 0) return Error { shown (*ref) + " isn't a track; library finds their refs, such as t812" };

    const auto track = tracks.find (id);
    if (track == nullptr)   return Error { "there is no track " + shown (*ref) + "; library finds them" };
    if (track->isMissing)   return Error { shown (*ref) + " can't be played: its file is missing" };
    if (track->analysis == nullptr || barsOf (*track) <= 0) return Error { shown (*ref) + " has no beat grid yet; run jobs analyze(" + control::refOf ('t', id) + ") first" };
    return track;
}

//==============================================================================
int PlanEditor::insertItem (const Track& track, int after)
{
    Item item;
    item.id = newId();
    item.track = track.id;
    item.author = author;
    item.why = why;

    const auto place = std::find_if (edited.items.begin(), edited.items.end(), [after] (auto& i) { return i.id == after; });
    edited.items.insert (place == edited.items.end() ? place : place + 1, item);
    return item.id;
}

void PlanEditor::removeItem (int id)
{
    std::erase_if (edited.items, [id] (auto& i) { return i.id == id; });
    std::erase_if (edited.mixes, [id] (auto& m) { return m.from == id || m.to == id; });
    std::erase_if (edited.layers, [id] (auto& l) { return l.over == id; });
    std::erase_if (edited.hits, [id] (auto& h) { return h.over == id; });
    std::erase_if (edited.gestures, [id] (auto& g) { return g.over == id; });
}

void PlanEditor::repairMixes()
{
    std::erase_if (edited.mixes, [this] (auto& m)
    {
        const auto* next = edited.after (m.from);
        return next == nullptr || next->id != m.to;
    });

    std::vector<Mix> inOrder;

    for (std::size_t i = 0; i + 1 < edited.items.size(); ++i)
    {
        const auto &from = edited.items[i], &to = edited.items[i + 1];

        if (const auto* there = edited.mixOutOf (from.id))
        {
            inOrder.push_back (*there);
            continue;
        }

        auto made = makeMix (edited, from, to, tracks);
        made.id = newId();
        made.author = author;
        touchedMixes.insert (made.id);
        inOrder.push_back (made);
        notes.push_back (control::refOf ('x', made.id) + " was written for you: " + control::refOf ('i', from.id) + "@" + printBars (made.atBar + 1)
                         + " > " + control::refOf ('i', to.id) + "@" + printBars (made.inBar + 1) + " len=" + printBars (made.bars) + " " + made.style);
    }

    edited.mixes = std::move (inOrder);
}

/** Lanes that say what the style says anyway. An agent that sends back a mix as it was printed has not decided
    on each of them, and they should go on following the style when the mix changes. */
void PlanEditor::leaveToStyle (Mix& m) const
{
    auto plain = m;
    const auto isByHand = [] (auto& l) { return ! l.isFromStyle; };
    if (std::erase_if (plain.outLanes, isByHand) + std::erase_if (plain.inLanes, isByHand) == 0) return;
    if (! applyStyle (plain, edited, tracks)) return;

    // As they are printed: -4 dB that was read back isn't the same number to the last bit.
    const auto compare = [] (std::vector<Lane>& lanes, const std::vector<Lane>& byStyle)
    {
        for (auto& l : lanes)
            for (auto& s : byStyle)
                if (s.param == l.param && print (s) == print (l)) l.isFromStyle = true;
    };
    compare (m.outLanes, plain.outLanes);
    compare (m.inLanes, plain.inLanes);
}

Status PlanEditor::finish()
{
    repairMixes();
    std::vector<std::string> problems;

    for (auto& m : edited.mixes)
    {
        if (touchedMixes.count (m.id) == 0 || m.style.empty()) continue;
        if (const auto status = applyStyle (m, edited, tracks); ! status)
            problems.push_back (control::refOf ('x', m.id) + ": " + status.error().message);
        else
            leaveToStyle (m);
    }

    if (! problems.empty()) return Error { joinProblems (problems) };
    return Ok {};
}
}
