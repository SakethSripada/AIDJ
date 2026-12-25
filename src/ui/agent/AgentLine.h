#pragma once

#include "engine/Telemetry.h"
#include "ui/plan/PlannedMoves.h"

namespace spritz::ui
{
/** What the top bar says about whoever plays: who it is, and what they are doing in one line. */
struct AgentLine
{
    enum class Who { agent, autopilot, person, nobody } who = Who::nobody;
    juce::String name, text;
    bool operator== (const AgentLine&) const = default;
};

AgentLine agentLine (const PlannedMoves&, const engine::Snapshot&, std::int64_t nowMs);

/** What an agent calls itself, for sentences: that of the booth, or the first there is. "The autopilot" without one. */
juce::String agentName (const session::State*);

/** Controls that a hand holds. The filter counts once, though it is two parameters. */
int countHeld (const engine::Snapshot&);
}
