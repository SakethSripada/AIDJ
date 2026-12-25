#include "control/script/PlanText.h"
#include "control/script/Statements.h"
#include "control/script/Values.h"
#include "control/tools/Tool.h"
#include "dsp/core/Numbers.h"
#include "plan/Notation.h"
#include <algorithm>
#include <cmath>

namespace spritz::control
{
using namespace session;

namespace
{
constexpr std::size_t mostItems = 40;           // 70 tokens each with their mixes

std::string itemLine (const Call& c, const plan::Item& i, bool isPlaying)
{
    const auto track = c.host.tracks().find (i.track);
    auto text = refOf ('i', i.id) + " " + refOf ('t', i.track) + " " + titleOf (track.get()) + (track != nullptr ? " " + soundOf (*track, i.semitones) : "")
                  + " | " + itemDetails (i, track.get());
    if (isPlaying)          text += " | playing";
    if (i.isAutomatic)      text += " | auto";
    return text;
}

/** Its tempo, when it begins and what the critic said, each after a bar. */
std::string mixStatus (const Call& c, const plan::Mix& m)
{
    const auto& state = *c.state;
    std::string text;

    if (const auto* place = state.timeline != nullptr ? state.timeline->findMix (m.id) : nullptr)
    {
        const auto& tempo = state.timeline->tempo;
        const auto from = printBpm (tempo.bpmAt ((double) place->start - 1)), to = printBpm (tempo.bpmAt ((double) place->end));
        text += " | " + (from == to ? from : from + ">" + to) + " BPM";
        if (isRunning (state))
            text += (place->startBeat <= c.host.snapshot().beat ? " | began " : " | begins ")
                      + clockText (c.host.now() + (std::int64_t) (1000 * secondsUntil (c.host, *state.timeline, place->startBeat)));
    }

    const auto report = state.reports.find (m.id);
    if (report == state.reports.end()) return text + " | not checked";
    for (auto& f : report->second.findings)
        if (f.level != critic::Finding::Level::fine && ! f.isIntended)
            return text + " | " + (f.level == critic::Finding::Level::fault ? "fault: " : "warning: ") + oneLine (f.text, 100);
    return text + " | checked: ok";
}

std::string mixSummary (const Call& c, const plan::Mix& m)      { return mixLine (m) + mixStatus (c, m); }

std::string whole (const Call& c, bool isPast)
{
    const auto& plan = *c.state->plan;
    const auto beat = isRunning (*c.state) ? c.host.snapshot().beat : -1.0;
    std::string text = "goal: " + (c.state->goal.empty() ? "none" : foreign (c.state->goal, 300));
    std::size_t shown = 0, before = 0;

    for (auto& i : plan.items)
    {
        const auto* place = c.state->timeline != nullptr ? c.state->timeline->find (i.id) : nullptr;
        const bool isOver = place != nullptr && place->endBeat <= beat, isPlaying = place != nullptr && place->startBeat <= beat && ! isOver;
        if (isOver != isPast) { before += isOver ? 1 : 0; continue; }
        if (++shown > mostItems) continue;

        text += "\n" + itemLine (c, i, isPlaying);
        for (auto& l : plan.layers) if (l.over == i.id) text += "\n  " + layerText (l, c.host.tracks().find (l.track).get());
        for (auto& h : plan.hits) if (h.over == i.id) text += "\n  " + hitText (h);
        for (auto& g : plan.gestures) if (g.over == i.id) text += "\n  " + gestureText (g);
        if (const auto* m = plan.mixOutOf (i.id)) text += "\n" + mixSummary (c, *m);
    }

    if (shown == 0) text += isPast ? "\nnothing has been played yet" : "\nnothing is planned. Find a track with library, then edit: add(t812)";
    if (shown > mostItems) text += "\nand " + std::to_string (shown - mostItems) + " items more; ask for one, such as i40";
    if (before > 0) text += "\n" + std::to_string (before) + " items have been played: plan(what='past')";
    return text;
}

std::string proposalText (const Call& c, const Proposal& p, bool withScript)
{
    auto text = refOf ('p', p.id) + " " + foreign (p.label) + " by " + oneLine (p.author, 40) + (p.why.empty() ? "" : ", because " + foreign (p.why, 200))
                  + ", made for r" + std::to_string (p.basedOn);
    if (p.result != nullptr && c.state->plan != nullptr) text += "\naccepting it now would make: " + listChanges (changesBetween (*c.state->plan, *p.result));
    if (p.result == nullptr) text += "\nit no longer fits the plan";
    if (withScript) text += "\nscript, as " + oneLine (p.author, 40) + " wrote it:\n" + foreign (onOneLine (p.script), 3000);
    return text;
}

ToolReply since (const Call& c, int revision)
{
    if (revision > c.state->revision) return Error { "there is no r" + std::to_string (revision) + " yet; the plan is at r" + std::to_string (c.state->revision) };
    std::string text;
    int count = 0;

    for (auto& r : c.state->history)
    {
        if (r.number <= revision) continue;
        if (++count > 20) continue;
        text += "\nr" + std::to_string (r.number) + " " + clockText (r.at) + " " + oneLine (r.author, 40) + ": " + foreign (r.label)
                  + (r.undoes > 0 ? " took back r" + std::to_string (r.undoes) : "") + (r.why.empty() ? "" : " because " + foreign (r.why, 160));
        if (! r.script.empty()) text += "\n  " + foreign (onOneLine (r.script), 300);
    }

    if (count == 0) return Answer { "nothing has changed since r" + std::to_string (revision) };
    if (count > 20) text += "\nand " + std::to_string (count - 20) + " more";
    return Answer { std::to_string (count) + (count == 1 ? " change" : " changes") + " since r" + std::to_string (revision) + ":" + text };
}
}

ToolReply planTool (const Call& c)
{
    if (const auto from = c.number ("since")) return since (c, *from);
    if (c.state->plan == nullptr) return Answer { "nothing is planned. Find a track with library, then edit: add(t812)" };

    const auto& state = *c.state;
    const auto& plan = *state.plan;
    const auto what = std::string (dsp::trimmed (c.text ("what")));

    if (what.empty() || what == "ahead" || what == "past") return Answer { whole (c, what == "past") };

    if (what == "proposals")
    {
        std::string text;
        for (auto& p : state.proposals) text += (text.empty() ? "" : "\n") + proposalText (c, p, false);
        return Answer { text.empty() ? "no proposals are open" : text };
    }

    if (const auto id = (int) refNumber (what, 'x'); id != 0)
        if (const auto* m = plan.mix (id))
        {
            // What isn't notation is a comment, so that all of it can be sent back with changes.
            auto text = mixText (*m) + "\n#" + mixStatus (c, *m);
            if (! m->why.empty()) text += "\n# " + oneLine (m->author, 40) + ": " + foreign (m->why, 300);
            return Answer { text };
        }

    if (const auto id = (int) refNumber (what, 'i'); id != 0)
        if (const auto* i = plan.item (id))
        {
            auto text = itemLine (c, *i, false);
            if (const auto* m = plan.mixInto (id)) text += "\nin by " + mixSummary (c, *m);
            if (const auto* m = plan.mixOutOf (id)) text += "\nout by " + mixSummary (c, *m);
            for (auto& l : plan.layers) if (l.over == id) text += "\n" + layerText (l, c.host.tracks().find (l.track).get());
            for (auto& h : plan.hits) if (h.over == id) text += "\n" + hitText (h);
            for (auto& g : plan.gestures) if (g.over == id) text += "\n" + gestureText (g);
            if (! i->why.empty()) text += "\nput there by " + oneLine (i->author, 40) + ": " + foreign (i->why, 300);
            return Answer { text };
        }

    if (const auto id = (int) refNumber (what, 'l'); id != 0)
        for (auto& l : plan.layers) if (l.id == id) return Answer { layerText (l, c.host.tracks().find (l.track).get()) };
    if (const auto id = (int) refNumber (what, 'h'); id != 0)
        for (auto& h : plan.hits) if (h.id == id) return Answer { hitText (h) };
    if (const auto id = (int) refNumber (what, 'm'); id != 0)
        for (auto& g : plan.gestures) if (g.id == id) return Answer { gestureText (g) };
    if (const auto id = (int) refNumber (what, 'p'); id != 0)
        for (auto& p : state.proposals) if (p.id == id) return Answer { proposalText (c, p, true) };

    return Error { "there is no " + foreign (what, 40) + " in the plan; leave out what to see all of it, or write x7, i7, l3, 'past', 'proposals' or p3" };
}
}
