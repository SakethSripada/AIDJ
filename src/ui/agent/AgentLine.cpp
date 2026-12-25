#include "AgentLine.h"
#include "ui/support/Format.h"
#include <bit>

namespace spritz::ui
{
namespace
{
const session::AgentInfo* agentIn (const session::State* state)
{
    if (state == nullptr) return nullptr;
    for (auto& a : state->agents) if (a.hasBooth) return &a;
    return state->agents.empty() ? nullptr : &state->agents.front();
}

/** "Mixing Deck 2 in. Bass out in 3 bars" while two tracks are heard, else what comes next and when. */
juce::String presentAction (const PlannedMoves& moves, double beat, double bpm)
{
    const auto& timeline = *moves.state()->timeline;
    const plan::Timeline::MixPlace *mixing = nullptr, *next = nullptr;
    for (auto& m : timeline.mixes)
        if (m.startBeat <= beat && beat < m.endBeat) mixing = &m;
        else if (m.startBeat > beat && next == nullptr) next = &m;

    if (mixing != nullptr)
    {
        const auto* mix = moves.state()->plan->mix (mixing->id);
        const auto* in = mix != nullptr ? timeline.find (mix->to) : nullptr;
        juce::String text = in != nullptr ? "Mixing Deck " + juce::String (in->deck + 1) + " in" : juce::String ("Mixing");
        for (auto& m : moves.all())
            if (m.mix == mixing->id && m.startBeat > beat + 0.5) return text + ". " + m.label.upToFirstOccurrenceOf (",", false, false) + " " + distanceText (m.startBeat - beat);
        return text;
    }

    if (next != nullptr && next->startBeat - beat <= 32 * 4.0)
    {
        const auto* mix = moves.state()->plan->mix (next->id);
        const auto* in = mix != nullptr ? timeline.find (mix->to) : nullptr;
        return in != nullptr ? "Brings in Deck " + juce::String (in->deck + 1) + " " + distanceText (next->startBeat - beat) : juce::String ("Next mix ") + distanceText (next->startBeat - beat);
    }

    const int minutes = (int) ((timeline.endBeat - beat) / juce::jmax (1.0, bpm));
    return minutes > 0 ? "Listening. Planned for " + countText (minutes, "minute", "minutes") : juce::String ("Listening. The plan is about to end");
}
}

juce::String agentName (const session::State* state)
{
    const auto* agent = agentIn (state);
    return agent == nullptr ? juce::String ("The autopilot") : agent->name.empty() ? juce::String ("The agent") : juce::String (agent->name);
}

int countHeld (const engine::Snapshot& now)
{
    using engine::DeckParam;
    int held = std::popcount (now.masterHeld);
    for (int d = 0; d < engine::maxDecks; ++d)
    {
        for (const auto word : now.deckHeld[(std::size_t) d]) held += std::popcount (word);
        if (now.isHeld (engine::deckParam (d, DeckParam::lowPass)) && now.isHeld (engine::deckParam (d, DeckParam::highPass))) --held;
    }
    return held;
}

AgentLine agentLine (const PlannedMoves& moves, const engine::Snapshot& now, std::int64_t nowMs)
{
    using Who = AgentLine::Who;
    const auto* state = moves.state();
    const auto* agent = agentIn (state);
    const auto name = agentName (state);
    if (state == nullptr) return { Who::nobody, "No agent connected", {} };

    if (state->mode == session::Mode::handsOn)
        return { Who::person, "You are playing", state->giveBackBeat >= 0.0 ? name + " continues " + distanceText (state->giveBackBeat - now.beat) : agent != nullptr ? name + " is watching" : juce::String() };

    const bool hasPlan = state->plan != nullptr && state->timeline != nullptr && ! state->plan->items.empty() && ! state->timeline->places.empty();
    if (state->autopilotIsPlaying)
    {
        const auto silent = agent != nullptr ? (nowMs - agent->lastSeenAt) / 1000 : 0;
        return { Who::autopilot, "Autopilot", silent > 0 && agent->lastSeenAt > 0 ? name + " hasn't answered for " + juce::String (silent) + " s" : juce::String ("Carries on by itself") };
    }

    // What it has just told the person comes before what can be seen anyway.
    if (! state->sayings.empty())
        if (const auto& last = state->sayings.back(); nowMs - last.at < 12000)
            return { Who::agent, juce::String::fromUTF8 (last.who.c_str()), juce::String::fromUTF8 (last.text.c_str()) };

    if (hasPlan && state->mode == session::Mode::idle)
    {
        const auto count = countText ((int) state->plan->items.size(), "track", "tracks");
        const int minutes = juce::jmax (1, (int) std::lround ((double) (state->timeline->end - state->timeline->places.front().start) / (60.0 * 44100.0)));
        return { agent != nullptr ? Who::agent : Who::nobody, agent != nullptr ? name : juce::String ("No agent connected"), "The set is ready: " + count + ", " + countText (minutes, "minute", "minutes") };
    }
    if (agent == nullptr && ! hasPlan) return { Who::nobody, "No agent connected", "Play by hand, or connect one" };
    if (! hasPlan) return { Who::agent, name, "Ready. Nothing is planned yet" };
    if (state->mode == session::Mode::paused) return { Who::agent, name, "The set is paused" };
    const bool agentPlays = agent != nullptr && (agent->hasBooth || agent->permission >= session::Permission::perform);
    return { agentPlays ? Who::agent : Who::autopilot, agentPlays ? name : juce::String ("Autopilot"), presentAction (moves, now.beat, now.bpm) };
}
}
