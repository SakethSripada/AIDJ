#pragma once

#include "engine/CompiledPlan.h"
#include "plan/SetPlan.h"
#include <optional>

namespace spritz::plan
{
/** The value at `x` from 0 to 1 of a glide. The one definition of what the shapes mean. */
double glideValue (double from, double to, double x, Curve::Shape, engine::ParamInfo::Unit);

/** The curve of the engine that is the same, if it has one. Otherwise the glide has to be cut into pieces. */
std::optional<engine::LanePoint::Curve> engineCurve (double from, double to, Curve::Shape, engine::ParamInfo::Unit);
}
