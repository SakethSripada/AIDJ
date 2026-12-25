#pragma once

#include "engine/CompiledPlan.h"

namespace spritz::engine
{
/** The value of a lane at a frame of the plan. A step in it takes `glideFrames` to be complete, so it
    can't click. The frame is all that this depends on. */
float valueOf (const Lane&, double planFrame, double glideFrames);
}
