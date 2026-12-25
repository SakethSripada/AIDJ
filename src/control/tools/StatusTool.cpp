#include "control/script/MixPlaces.h"
#include "control/script/PlanText.h"
#include "control/script/Values.h"
#include "control/tools/Tool.h"
#include "dsp/core/Numbers.h"
#include "plan/Notation.h"
#include "plan/Words.h"
#include <algorithm>
#include <cmath>

namespace spritz::control
{
using namespace session;

namespace
{
std::string sectionAt (const TrackRef& track, double bar)
{
    if (track == nullptr || track->analysis == nullptr) return {};
    for (auto& s : track->analysis->sections)
        if (bar >= s.bar && bar < s.end()) return ", " + std::string (nameOf (s.kind)) + " e" + std::to_string ((int) std::lround (s.energy));
    return {};
}

std::string checked (const State& state, int mix)
{
    const auto report = state.reports.find (mix);
    if (report == state.reports.end()) return "not checked";
    if (report->second.hasFault()) return "checked: has faults";
    const auto& f = report->second.findings;
    return std::any_of (f.begin(), f.end(), [] (auto& x) { return x.level != critic::Finding::Level::fine && ! x.isIntended; }) ? "checked: warnings" : "checked: ok";
}

/** What hands hold, by item and lane: "i7.low". */
std::string heldText (const engine::Snapshot& snapshot, const State& state)
{
    std::vector<std::string> held;

    for (int deck = 0; deck < engine::maxDecks; ++deck)
    {
        const auto& d = snapshot.decks[(std::size_t) deck];
        auto name = "deck " + std::to_string (deck + 1);

        if (state.timeline != nullptr)
            for (auto& p : state.timeline->places)
                if (p.deck == deck && snapshot.beat >= p.startBeat && snapshot.beat < p.endBeat) name = refOf (p.isLayer ? 'l' : 'i', p.id);

        if (d.isTaken) held.push_back (name + " (the whole deck)");

        for (std::size_t i = 0; i < engine::deckParameters().size(); ++i)
            if (const engine::ParamId id { (std::uint8_t) deck, (std::uint8_t) i }; snapshot.isHeld (id))
                held.push_back (name + "." + std::string (plan::printedName (id)));
    }

    if (snapshot.tempoIsTaken) held.push_back ("the tempo");
    return held.empty() ? "holds nothing" : "holds " + joined (held) + ". Plan around it";
}

std::string attention (const Call& c)
{
    const auto& state = *c.state;
    std::vector<std::string> points;
    const auto beat = c.host.snapshot().beat;

    int unchecked = 0, automatic = 0, open = 0;
    std::string firstUnchecked, firstAutomatic;

    if (state.timeline != nullptr)
        for (auto& m : state.timeline->mixes)
        {
            if (m.startBeat < beat) continue;
            const auto report = state.reports.find (m.id);
            if (report == state.reports.end()) { if (unchecked++ == 0) firstUnchecked = refOf ('x', m.id); }
            else if (report->second.hasFault()) points.push_back (refOf ('x', m.id) + " has a fault: " + oneLine (report->second.findings.front().text, 120));
        }

    if (state.plan != nullptr && state.timeline != nullptr)
        for (auto& i : state.plan->items)
            if (const auto* place = state.timeline->find (i.id); i.isAutomatic && (place == nullptr || place->startBeat > beat) && automatic++ == 0)
                firstAutomatic = refOf ('i', i.id);

    for (auto& r : state.requests) if (r.answer.empty()) ++open;
    const auto more = [] (int n) { return n > 1 ? " and " + std::to_string (n - 1) + " more" : std::string(); };

    if (unchecked > 0)  points.push_back (firstUnchecked + more (unchecked) + " not checked by audition");
    if (automatic > 0)  points.push_back (firstAutomatic + more (automatic) + " from the autopilot; replace freely");
    if (open > 0)       points.push_back (std::to_string (open) + " open request" + (open > 1 ? "s" : ""));
    if (! state.proposals.empty()) points.push_back (std::to_string (state.proposals.size()) + " proposal" + (state.proposals.size() > 1 ? "s" : "") + " waiting for the human");
    if (state.autopilotIsPlaying) points.push_back ("the autopilot is choosing, because nothing else was planned");
    for (auto& j : state.jobs) if (! j.problem.empty()) { points.push_back (refOf ('j', j.id) + " failed: " + foreign (oneLine (j.problem), 100)); break; }
    return joined (points, "; ");
}

std::string decks (const engine::Snapshot& snapshot)
{
    std::string text = "\ndecks:";
    bool isEmpty = true;

    for (int i = 0; i < engine::maxDecks; ++i)
    {
        const auto& d = snapshot.decks[(std::size_t) i];
        if (! d.isLoaded) continue;
        isEmpty = false;
        text += "\n " + std::to_string (i + 1) + " t" + std::to_string (d.track) + (d.isPlaying ? " plays" : " stands") + " at bar " + plan::printBar (std::floor (d.beat) / 4);
        if (d.loopBeats > 0) text += ", loops " + dsp::printNumber (d.loopBeats / 4, 3) + " bars";
        if (d.isTaken) text += ", taken by hand";
    }

    return text + (isEmpty ? " all empty" : "");
}

std::string mixer (const engine::Snapshot& snapshot)
{
    std::string text = "\nmixer, only what isn't at its usual value:";

    for (int deck = 0; deck < engine::maxDecks; ++deck)
    {
        if (! snapshot.decks[(std::size_t) deck].isLoaded) continue;
        text += "\n " + std::to_string (deck + 1);
        const auto all = engine::deckParameters();

        for (std::size_t i = 0; i < all.size(); ++i)
        {
            const engine::ParamId id { (std::uint8_t) deck, (std::uint8_t) i };
            if (const auto value = snapshot.value (id); std::abs (value - all[i].defaultValue) > 1.0e-4f || snapshot.isHeld (id))
                text += " " + std::string (plan::printedName (id)) + "=" + plan::printValue (value, all[i]) + (snapshot.isHeld (id) ? "(held)" : "");
        }
    }

    return text + "\n loudness " + dsp::printNumber (snapshot.shortTermLoudness, 1) + " LUFS, limiter takes " + dsp::printNumber (snapshot.limiterReduction, 1) + " dB";
}

std::string history (const State& state)
{
    std::string text = "\nhistory:";
    const auto& all = state.history;
    for (std::size_t i = all.size() > 12 ? all.size() - 12 : 0; i < all.size(); ++i)
        text += "\n r" + std::to_string (all[i].number) + " " + clockText (all[i].at) + " " + oneLine (all[i].author, 40) + ": " + foreign (all[i].label)
                  + (all[i].undoes > 0 ? " took back r" + std::to_string (all[i].undoes) : "") + (all[i].why.empty() ? "" : " because " + foreign (all[i].why, 160));
    return text;
}

std::string agents (const State& state)
{
    std::string text = "\nagents:";
    for (auto& a : state.agents)
        text += "\n " + oneLine (a.name, 40) + " (" + oneLine (a.client, 40) + ") " + std::string (nameOf (a.permission)) + (a.hasBooth ? ", has the booth" : "")
                  + (a.isWaiting ? ", waits" : a.doing.empty() ? "" : ", " + oneLine (a.doing, 80));
    text += "\nthe human's rules: " + (state.houseRules.empty() ? "none written" : foreign (state.houseRules, 1500));
    return text + "\nnotes from agents: " + (state.notes.empty() ? "none" : foreign (state.notes, 1500));
}

std::string limits (const Call& c)
{
    return "\nlimits: a change has to begin at least " + durationText ((double) (c.host.fence().frame - c.host.snapshot().frame) / c.host.sampleRate())
             + " from now. Scripts up to 64 KB, 30 edits a minute, 2 auditions at a time. Nobody but the human can delete files, pass the limiter, give permissions or take back what the human holds";
}
}

ToolReply statusTool (const Call& c)
{
    const auto& state = *c.state;
    const auto snapshot = c.host.snapshot();
    std::string text;

    if (state.timeline != nullptr && state.plan != nullptr && isRunning (state))
    {
        const auto now = placeAt (*state.timeline, snapshot.beat);
        if (now.item != nullptr)
        {
            const auto track = c.host.tracks().find (now.item->track);
            text += "playing " + refOf ('i', now.item->id) + " " + titleOf (track.get()) + " bar " + std::to_string ((int) std::floor (now.bar) + 1)
                      + (track != nullptr ? " of " + printBars (barsOf (*track)) : "") + sectionAt (track, now.bar) + ", " + printBpm (snapshot.bpm) + " BPM, "
                      + dsp::printNumber (snapshot.shortTermLoudness, 1) + " LUFS\n";
        }

        for (auto& m : state.timeline->mixes)
        {
            if (m.endBeat <= snapshot.beat) continue;
            const auto* mix = state.plan->mix (m.id);
            if (mix == nullptr) continue;
            const auto* to = state.plan->item (mix->to);
            text += (m.startBeat <= snapshot.beat ? "now " : "next ") + refOf ('x', m.id) + " to " + refOf ('i', mix->to) + " "
                      + titleOf (to != nullptr ? c.host.tracks().find (to->track).get() : nullptr) + " at bar " + plan::printBar (mix->atBar) + " of " + refOf ('i', mix->from)
                      + (m.startBeat <= snapshot.beat ? ", until " + clockText (c.host.now() + (std::int64_t) (1000 * secondsUntil (c.host, *state.timeline, m.endBeat)))
                                                      : ", in " + durationText (secondsUntil (c.host, *state.timeline, m.startBeat)))
                      + ", " + checked (state, m.id) + "\n";
            break;
        }
    }

    std::vector<std::string> others;
    bool hasBooth = false;
    for (auto& a : state.agents)
    {
        if (a.connection == c.by.connection) hasBooth = a.hasBooth;
        else others.push_back (oneLine (a.name, 40) + " (" + std::string (nameOf (a.permission)) + (a.hasBooth ? ", has the booth" : "") + ")");
    }

    text += "you: " + c.by.name + ", " + std::string (nameOf (c.by.permission)) + (hasBooth ? ", have the booth" : "");
    if (! others.empty()) text += ". also here: " + joined (others);
    if (c.by.permission == Permission::observe) text += "\nyou can look and listen, but change nothing until the human allows it in Spritz DJ. Say so to them";
    text += "\nhuman " + heldText (snapshot, state);
    if (state.mode == Mode::handsOn) text += "\nthe human has taken over everything. The plan waits, and what you change in it becomes a proposal";
    text += "\nattention: " + attention (c);
    text += "\ngoal: " + (state.goal.empty() ? "none" : foreign (state.goal, 300));
    if (state.isRecording) text += "\nrecording";
    if (! state.houseRules.empty()) text += "\nthe human's rules: " + foreign (state.houseRules, 1500);
    text += "\nlast event e" + std::to_string (state.lastEvent);

    const auto show = dsp::lowerCase (c.text ("show"));
    const auto wants = [&] (const char* word) { return show.find (word) != std::string::npos; };
    if (wants ("deck"))     text += decks (snapshot);
    if (wants ("mixer"))    text += mixer (snapshot);
    if (wants ("hist"))     text += history (state);
    if (wants ("agent"))    text += agents (state);
    if (wants ("limit"))    text += limits (c);

    if (wants ("log"))
    {
        text += "\nlog:";
        for (auto& e : c.host.eventsSince (state.lastEvent > 20 ? state.lastEvent - 20 : 0)) text += "\n " + eventText (e);
    }

    return Answer { text };
}
}
