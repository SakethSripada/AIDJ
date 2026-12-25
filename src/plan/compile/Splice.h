#pragma once

#include "engine/CompiledPlan.h"
#include <string>
#include <vector>

namespace spritz::plan
{
/** Gives `next` the past of `current`: up to its validFrom it plays exactly the same. What has changed there
    nevertheless takes effect at validFrom, in the middle of whatever it is. */
void keepPast (engine::CompiledPlan& next, const engine::CompiledPlan& current, std::vector<std::string>& notices);

/** What the engine makes of a lane at a frame. */
float laneValueAt (const std::vector<engine::LanePoint>&, Frame);

/** Which frame of the recording a segment plays at a frame of the set. */
double sourceFrameAt (const engine::Segment&, const TempoMap&, double frame);
}
