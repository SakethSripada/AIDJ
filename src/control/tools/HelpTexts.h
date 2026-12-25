#pragma once

#include "control/script/PlanEditor.h"

namespace spritz::control
{
/** The calls of live, session and jobs, as help prints them. The tests run every example. */
std::span<const CommandHelp> liveCommands();
std::span<const CommandHelp> sessionCommands();
std::span<const CommandHelp> jobsCommands();

/** How to play a good set, for a model that knows music but has never stood in a booth. */
std::string_view guideText();
std::string_view metricsText();
}
