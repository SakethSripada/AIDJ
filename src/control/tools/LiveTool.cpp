#include "control/script/MixPlaces.h"
#include "control/script/ScriptEdit.h"
#include "control/script/Statements.h"
#include "control/script/Values.h"
#include "control/tools/Tool.h"
#include "dsp/core/Numbers.h"
#include "plan/Moves.h"
#include "plan/Notation.h"
#include <algorithm>
#include <cmath>

/** What an agent does to the track that is playing. A call from a model arrives some seconds after it was
    thought of, so nothing here pretends to be immediate: each action becomes an edit of the plan at the first
    bar, beat or phrase that is still free. So it lands on the beat, is seen in the plan, and can be undone. */
namespace spritz::control
{
using namespace session;

namespace
{
struct Action
{
    std::vector<std::string> lines;             // of the script
    std::string text;                           // for the reply: "loop of 4 bars"
    double bar = 0;                             // of the track, where it is first heard
    int item = 0;
};

std::string barsText (double bars)      { return printBars (bars) + (bars == 1.0 ? " bar" : " bars"); }

/** The item that will be playing at the fence, and what is known about it. */
struct Playing
{
    const Call& call;
    const plan::Item& item;
    const plan::Timeline::Place& place;
    TrackRef track;
    double fenceBeat;

    std::string ref() const         { return refOf ('i', item.id); }
    double fenceBar() const         { return place.trackBeatAt (fenceBeat) / 4; }
    double bars() const             { return track != nullptr ? barsOf (*track) : 0; }

    /** Bars as heard since the item came in, which is how its lanes count. */
    double heardBars (double bar) const
    {
        return (beatOf (*call.state->timeline, item.id, bar).value_or (place.startBeat) - place.startBeat) / 4;
    }

    Status mayMove (std::string_view lane) const
    {
        const auto snapshot = call.host.snapshot();
        if (snapshot.decks[(std::size_t) place.deck].isTaken) return Error { "the human has taken the deck of " + ref() + "; plan around it, or wait for 'human'" };
        if (const auto id = plan::findParam (lane); id && snapshot.isHeld ({ (std::uint8_t) place.deck, id->index }))
            return Error { "the human holds " + ref() + "." + std::string (plan::printedName (*id)) + "; plan around it, or wait for 'human'" };
        return Ok {};
    }
};

/** Where an action begins: the first free bar unless at= says something else. */
Result<double> startOf (const Playing& p, Arguments& a)
{
    const auto* at = a.named ("at");
    const auto fence = p.fenceBar();

    if (at == nullptr || *at == "bar")          return std::ceil (fence - 1.0e-6);
    if (*at == "beat" || *at == "now")          return std::ceil (fence * 4 - 1.0e-6) / 4;
    if (*at == "phrase")
    {
        const auto phrase = p.track != nullptr ? phraseFrom (*p.track, fence) : std::nullopt;
        if (! phrase) return Error { p.ref() + " has no phrase left; use at=bar" };
        return *phrase;
    }

    auto text = std::string_view (*at);
    if (text.starts_with (p.ref() + ":")) text.remove_prefix (p.ref().size() + 1);
    const auto bar = readBar (text, p.bars());
    if (! bar) return Error { "at: " + bar.error().message + ". It can be bar, beat, phrase or a bar of the track" };
    if (*bar < fence) return Error { "at=" + std::string (text) + " is too late: the first bar that is free is " + plan::printBar (std::ceil (fence)) };
    return *bar;
}

/** The lane as it is, with a move from a bar on. Steps that would cross it make way; what comes later stays. */
plan::Lane withMove (const Playing& p, const plan::Lane& wanted, double start, double over, std::optional<double> backAfter)
{
    const auto name = plan::printedLaneName (wanted.param);
    const auto found = std::find_if (p.item.lanes.begin(), p.item.lanes.end(), [&] (auto& l) { return plan::printedLaneName (l.param) == name; });
    const auto* info = plan::findLaneInfo (wanted.param);
    const plan::Curve old = found != p.item.lanes.end() ? found->curve : plan::Curve { info->defaultValue, {} };

    // A glide that is under way is let finish, since its beginning has been heard already.
    for (auto& s : old.steps) if (s.startBar < start && s.endBar > start) start = s.endBar;

    const auto end = start + over + backAfter.value_or (0);
    const auto before = old.valueAt (start, info->unit), after = old.valueAt (end, info->unit);
    plan::Lane lane { wanted.param, { old.first, {} }, false };
    using Shape = plan::Curve::Shape;

    for (auto& s : old.steps) if (s.endBar <= start) lane.curve.steps.push_back (s);
    lane.curve.steps.push_back ({ start, start + over, wanted.curve.first, over > 0 ? Shape::glide : Shape::jump });
    if (backAfter) lane.curve.steps.push_back ({ end, end, found != p.item.lanes.end() ? after : before, Shape::jump });
    for (auto& s : old.steps) if (s.startBar >= end && s.endBar > start) lane.curve.steps.push_back (s);
    return lane;
}

Result<Action> moveLane (const Playing& p, Arguments& a, std::string_view lane, const std::string& value, std::optional<double> backAfter)
{
    const auto wanted = plan::parseLane (lane, value);
    if (! wanted) return wanted.error();
    if (const auto free = p.mayMove (wanted->param); ! free) return free.error();

    double over = 0;
    if (const auto* text = a.named ("over"))
    {
        const auto length = readBars (*text, 0, 64);
        if (! length) return Error { "over: " + length.error().message };
        over = *length;
    }

    const auto bar = startOf (p, a);
    if (! bar) return bar.error();

    // While two tracks are mixed, the lanes of the mix decide and the item's own wait.
    const auto beat = beatOf (*p.call.state->timeline, p.item.id, *bar).value_or (p.fenceBeat);
    for (auto& m : p.call.state->timeline->mixes)
    {
        const auto* mix = p.call.state->plan->mix (m.id);
        if (mix == nullptr || beat < m.startBeat || beat >= m.endBeat || (mix->from != p.item.id && mix->to != p.item.id)) continue;
        return Error { "x" + std::to_string (m.id) + " is going on there, so its lanes decide. Use edit: x" + std::to_string (m.id) + (mix->from == p.item.id ? ".out." : ".in.")
                       + std::string (plan::printedLaneName (wanted->param)) + " = ..., with bars from the start of the mix" };
    }

    const auto merged = withMove (p, *wanted, p.heardBars (*bar), over, backAfter);
    const auto& info = *plan::findLaneInfo (wanted->param);
    const auto name = std::string (plan::printedLaneName (wanted->param));
    return Action { { p.ref() + "." + plan::print (merged) },
                    name + " to " + plan::print (plan::Curve { wanted->curve.first, {} }, info) + (over > 0 ? " over " + barsText (over) : "")
                        + (backAfter ? " for " + barsText (*backAfter) : ""), *bar, p.item.id };
}

Result<Action> loop (const Playing& p, Arguments& a)
{
    if (const auto free = p.mayMove (""); ! free) return free.error();
    const auto *len = a.next ("len"), *times = a.named ("times");
    const auto bars = readBars (len != nullptr ? *len : "4", 1.0 / 16, 32);
    if (! bars) return Error { "len: " + bars.error().message };
    const auto rounds = readWhole (times != nullptr ? *times : "4", 2, 64);
    if (! rounds) return Error { "times: " + rounds.error().message };
    const auto bar = startOf (p, a);
    if (! bar) return bar.error();

    const auto count = std::to_string (*rounds);
    return Action { { p.ref() + ".loop(" + plan::printBar (*bar) + ", len=" + printBars (*bars) + ", times=" + count + ")" },
                    "loop of " + barsText (*bars) + ", " + count + " times; exit(" + p.ref() + ") ends it earlier", *bar, p.item.id };
}

Result<Action> exitLoop (const Playing& p)
{
    if (const auto free = p.mayMove (""); ! free) return free.error();

    for (auto& l : p.item.loops)
    {
        const auto start = beatOf (*p.call.state->timeline, p.item.id, l.bar);
        const auto round = l.bars * 4 * p.item.tempoRatio;
        if (! start || p.fenceBeat >= *start + round * l.times) continue;

        const int played = std::max (1, (int) std::ceil ((p.fenceBeat - *start) / round - 1.0e-6));
        const auto line = p.ref() + (p.fenceBeat < *start ? ".unloop(" + plan::printBar (l.bar) + ")"
                                                          : ".loop(" + plan::printBar (l.bar) + ", len=" + printBars (l.bars) + ", times=" + std::to_string (played) + ")");
        if (p.fenceBeat >= *start && played >= l.times) return Error { "this is the last round of the loop, so it ends by itself" };
        return Action { { line }, "the loop at bar " + plan::printBar (l.bar) + " ends after round " + std::to_string (played), l.bar + l.bars, p.item.id };
    }

    return Error { p.ref() + " has no loop ahead" };
}

Result<Action> jump (const Playing& p, Arguments& a, double target)
{
    if (const auto free = p.mayMove (""); ! free) return free.error();
    const auto bar = startOf (p, a);
    if (! bar) return bar.error();
    return Action { { p.ref() + ".skip(" + plan::printBar (*bar) + ", to=" + plan::printBar (target) + ")" }, "jump to bar " + plan::printBar (target), *bar, p.item.id };
}

Result<Action> jumpToCue (const Playing& p, Arguments& a, const std::string& number)
{
    const auto slot = readWhole (number, 1, 64);
    if (! slot) return slot.error();
    if (p.track != nullptr && p.track->analysis != nullptr)
        for (auto& cue : p.track->cues)
            if (cue.slot == *slot - 1) return jump (p, a, std::max (0.0, std::round (p.track->analysis->grid.beatAt (cue.seconds)) / 4));
    return Error { p.ref() + " has no cue " + std::to_string (*slot) + "; track shows its cues" };
}

/** A move from the list of moves. Said to be over at a phrase, it begins early enough, or leads into the next one. */
Result<Action> gesture (const Playing& p, Arguments& a, const std::string& name)
{
    const auto* move = plan::findMove (name);
    if (move == nullptr)
    {
        std::string all;
        for (auto& m : plan::moves()) all += (all.empty() ? "" : ", ") + std::string (m.name);
        return Error { "there is no move '" + oneLine (name, 40) + "'; there are " + all };
    }
    if (const auto free = p.mayMove (""); ! free) return free.error();
    for (auto& lane : plan::lanesOf (*move)) if (const auto free = p.mayMove (lane); ! free) return free.error();

    double bars = move->usualBars;
    if (const auto* len = a.named ("len"))
    {
        const auto length = readBars (*len, move->shortestBars, move->longestBars);
        if (! length) return Error { "len: " + length.error().message };
        bars = *length;
    }

    double bar = 0;
    if (const auto* to = a.named ("to"))
    {
        if (a.named ("at") != nullptr) return Error { "a move has either at= or to=" };
        const auto earliest = std::ceil (p.fenceBar() - 1.0e-6) + bars * p.item.tempoRatio;
        std::optional<double> end;
        if (*to == "phrase") end = p.track != nullptr ? phraseFrom (*p.track, earliest) : std::nullopt;
        else if (const auto read = readBar (*to, p.bars() + 1)) end = *read;
        else return Error { "to: " + read.error().message };
        if (! end) return Error { p.ref() + " has no phrase left; use at=bar" };
        if (*end < earliest) return Error { "to=" + *to + " is too early for " + barsText (bars) + "; the first bar it can lead into is " + plan::printBar (earliest) };
        bar = *end - bars * p.item.tempoRatio;
    }
    else
    {
        const auto start = startOf (p, a);
        if (! start) return start.error();
        bar = *start;
    }

    auto line = "perform('" + std::string (move->name) + "', over=" + p.ref() + ", at=" + plan::printBar (bar) + ", len=" + printBars (bars);
    if (const auto* amount = a.named ("amount")) { const auto read = readAmount (*amount); if (! read) return read.error(); line += ", amount=" + std::to_string ((int) std::lround (*read * 100)) + "%"; }
    if (const auto* notes = a.named ("notes"))   { const auto read = readNotes (*notes); if (! read) return read.error(); line += ", notes='" + *notes + "'"; }
    return Action { { line + ")" }, std::string (move->name) + ", " + barsText (bars), bar, p.item.id };
}

Result<Action> hit (const Playing& p, Arguments& a, const std::string& sample)
{
    const auto bar = startOf (p, a);
    if (! bar) return bar.error();
    if (sample.find ('\'') != std::string::npos) return Error { "there is no such sample" };
    std::string line = "hit('" + oneLine (sample, 60) + "', over=" + p.ref() + ", at=" + plan::printBar (*bar);
    if (const auto* gain = a.named ("gain")) { const auto read = readDecibels (*gain); if (! read) return read.error(); line += ", gain=" + printDecibels (*read); }
    return Action { { line + ")" }, "sample '" + oneLine (sample, 60) + "'", *bar, p.item.id };
}

/** One knob: to the left it takes the highs away, to the right the lows. */
Result<Action> filter (const Playing& p, Arguments& a, const std::string& position)
{
    const auto number = dsp::readNumber (position);
    if (! number || std::abs (*number) > 1) return Error { "filter needs a position from -1 (only lows) over 0 (off) to 1 (only highs)" };
    const bool isLowPass = *number < 0;
    const auto hertz = isLowPass ? 20000 * std::pow (150.0 / 20000, -*number) : 20 * std::pow (6000.0 / 20, *number);
    return moveLane (p, a, isLowPass ? "lowpass" : "highpass", std::to_string ((int) std::lround (hertz)) + "Hz", {});
}

Result<Action> perform (const Playing& p, const Statement& s, Arguments& a)
{
    const auto needs = [&] (const char* name, const char* example) -> Result<std::string>
    {
        const auto* found = a.next (name);
        if (found == nullptr) return Error { s.name + " needs more, as in " + example };
        return *found;
    };

    if (s.name == "loop")       return loop (p, a);
    if (s.name == "exit")       return exitLoop (p);

    if (s.name == "jump")
    {
        const auto to = needs ("to", "jump(i7, 97)");
        const auto bar = to ? readBar (*to, p.bars()) : Result<double> (to.error());
        return bar ? jump (p, a, *bar) : bar.error();
    }

    if (s.name == "cue")
    {
        const auto number = needs ("cue", "cue(i7, 3)");
        return number ? jumpToCue (p, a, *number) : number.error();
    }

    if (s.name == "perform")
    {
        const auto move = needs ("move", "perform(i7, 'scratch', at=beat)");
        return move ? gesture (p, a, *move) : move.error();
    }

    if (s.name == "hit")
    {
        const auto sample = needs ("sample", "hit(i7, 'impact', at=phrase)");
        return sample ? hit (p, a, *sample) : sample.error();
    }

    if (s.name == "filter")
    {
        const auto position = needs ("position", "filter(i7, 0.3)");
        return position ? filter (p, a, *position) : position.error();
    }

    if (s.name == "fade")
    {
        const auto gain = needs ("gain", "fade(i7, -6, over=8)");
        return gain ? moveLane (p, a, "vol", *gain, {}) : gain.error();
    }

    // stem(i7, vocals, off), eq(i7, low, -6) and fx(i7, echo, 40%, len=1)
    const auto example = s.name == "stem" ? "stem(i7, vocals, off)" : s.name == "eq" ? "eq(i7, low, -6)" : "fx(i7, echo, 40%, len=1)";
    const auto lane = needs ("what", example);
    if (! lane) return lane.error();
    const auto value = needs ("value", example);
    if (! value) return value.error();

    std::optional<double> length;
    if (s.name == "fx" || a.named ("len") != nullptr)
    {
        const auto* text = a.named ("len");
        const auto bars = readBars (text != nullptr ? *text : "1", 1.0 / 16, 64);
        if (! bars) return Error { "len: " + bars.error().message };
        length = *bars;
    }

    return moveLane (p, a, *lane, *value, length);
}

const std::vector<std::string> itemCommands { "loop", "exit", "jump", "cue", "stem", "fx", "eq", "filter", "fade", "perform", "hit" };

/** hold and skip change the course of the set itself, so they stand alone. */
Result<Answer> steer (const Call& c, const Statement& s)
{
    Arguments a (s);

    if (s.name == "hold")
    {
        const auto* text = a.next ("bars");
        const auto bars = readWhole (text != nullptr ? *text : "8", 1, 128);
        if (! bars) return Error { "hold: " + bars.error().message };
        if (const auto done = a.finish ("hold", "hold(8)"); ! done) return done.error();
        if (const auto done = c.host.keepPlaying (*bars, c.by); ! done) return done.error();
        return Answer { "ok, the track plays " + std::to_string (*bars) + " bars longer, and what follows comes later" };
    }

    const auto* style = a.named ("style");
    if (const auto done = a.finish ("skip", "skip(style='echo out')"); ! done) return done.error();
    if (const auto done = c.host.skipToNext (c.by, style != nullptr ? *style : ""); ! done) return done.error();
    return Answer { "ok, the next mix begins as soon as it can" };
}

Status mayAct (const Call& c)
{
    if (c.state->mode == Mode::handsOn) return Error { "the human has taken over everything. Leave the sound to them; what you plan becomes a proposal" };
    if (const auto allowed = mustBeAllowed (c.by, Permission::perform, "live"); ! allowed) return allowed;
    if (c.state->mode != Mode::playing || c.state->timeline == nullptr) return Error { "nothing is playing. Use edit" };

    std::string holder;
    for (auto& agent : c.state->agents)
        if (agent.hasBooth) { if (agent.connection == c.by.connection) return Ok {}; holder = oneLine (agent.name, 40); }

    return Error { holder.empty() ? "live needs the booth, which is free: call session with control('take') first"
                                  : "live needs the booth, and " + holder + " has it. Only the human can take it from another agent. You can still use edit" };
}
}

ToolReply liveTool (const Call& c)
{
    if (const auto status = mayAct (c); ! status) return status.error();
    const auto script = c.text ("script");
    if (script.size() > 4096) return Error { "at most 4 KB of live calls at a time; use edit for more" };
    const auto statements = parseStatements (script);
    if (! statements) return statements.error();
    if (statements->empty()) return Error { "the script is empty" };

    const auto isSteering = [] (auto& s) { return s.name == "hold" || s.name == "skip"; };
    if (std::any_of (statements->begin(), statements->end(), isSteering))
    {
        if (statements->size() > 1) return Error { "hold and skip change everything that follows, so send them by themselves" };
        return steer (c, statements->front());
    }

    // The fence moves on while the edit is made, so there is a beat to spare.
    const auto fenceBeat = c.host.fence().beat + 1;
    const auto& timeline = *c.state->timeline;
    std::vector<std::string> problems, lines, texts, names;
    double firstBeat = 1.0e18;

    // Several moves of one lane build on each other.
    auto plan = *c.state->plan;

    for (auto& s : *statements)
    {
        const auto fail = [&] (const std::string& e) { problems.push_back ("line " + std::to_string (s.line) + ": " + e); };

        if (s.kind != Statement::Kind::call || ! s.object.empty() || std::find (itemCommands.begin(), itemCommands.end(), s.name) == itemCommands.end())
        {
            const auto nearest = s.kind == Statement::Kind::call ? nearestWord (s.name, itemCommands) : "";
            fail ("live has " + joined (itemCommands, " ") + " hold skip" + (nearest.empty() ? "" : "; did you mean " + nearest + "?") + " Anything else goes into edit");
            continue;
        }

        Arguments a (s);
        const auto* ref = a.next ("item");
        const auto* item = ref != nullptr ? plan.item ((int) refNumber (*ref, 'i')) : nullptr;
        if (item == nullptr) { fail (s.name + " needs the item that plays, as in " + s.name + "(i7, ...)"); continue; }

        const auto* place = timeline.find (item->id);
        if (place == nullptr || fenceBeat < place->startBeat || fenceBeat >= place->endBeat)
        {
            const auto now = placeAt (timeline, fenceBeat);
            fail (*ref + " isn't playing when this could be heard" + (now.item != nullptr ? "; " + refOf ('i', now.item->id) + " is" : "") + ". Use edit for what comes later");
            continue;
        }

        const Playing playing { c, *item, *place, c.host.tracks().find (item->track), fenceBeat };
        const auto action = perform (playing, s, a);
        if (! action) { fail (action.error().message); continue; }
        if (const auto finished = a.finish (s.name, "help('" + s.name + "') shows how it is written"); ! finished) { fail (finished.error().message); continue; }

        const auto beat = beatOf (timeline, item->id, action->bar).value_or (fenceBeat);
        firstBeat = std::min (firstBeat, beat);
        texts.push_back (action->text + ", from bar " + plan::printBar (action->bar) + " of " + *ref + ", in " + durationText (secondsUntil (c.host, timeline, beat)));
        names.push_back (action->text.substr (0, action->text.find (';')));
        lines.insert (lines.end(), action->lines.begin(), action->lines.end());

        if (const auto soFar = edit ({ plan, c.host.tracks(), action->lines.front(), c.by.name, "" })) plan = soFar->plan;
    }

    if (! problems.empty()) return Error { "nothing done\n" + joinProblems (problems) };

    EditRequest request;
    request.script = joined (lines, "\n");
    request.label = oneLine (joined (names, ", "), 90);
    if (! request.label.empty() && request.label[0] >= 'a' && request.label[0] <= 'z') request.label[0] = (char) (request.label[0] - 'a' + 'A');
    request.why = oneLine (c.text ("why"), 300);
    request.by = c.by;
    const auto result = c.host.edit (request);
    if (! result) return Error { "nothing done\n" + result.error().message };

    std::string text = "ok, " + joined (texts, "\n");
    for (auto& n : result->notices) text += "\nnote: " + oneLine (n);

    const auto now = c.host.state();
    if (now->timeline != nullptr)
        for (auto& m : now->timeline->mixes)
            if (m.endBeat > firstBeat)
            {
                text += "\n" + refOf ('x', m.id) + (m.startBeat <= c.host.snapshot().beat ? " goes on" : " begins in " + durationText (secondsUntil (c.host, *now->timeline, m.startBeat)));
                break;
            }
    return Answer { text };
}
}
