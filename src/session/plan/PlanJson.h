#pragma once

#include "plan/SetPlan.h"
#include <nlohmann/json_fwd.hpp>
#include <optional>

namespace spritz::session
{
/** A plan with everything in it, for the journal. Agents and people read the notation instead. */
nlohmann::json toJson (const plan::SetPlan&);

/** Nothing if it isn't a plan. */
std::optional<plan::SetPlan> planFromJson (const nlohmann::json&);
}
