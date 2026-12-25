#pragma once

#include "plan/SetPlan.h"

namespace spritz::session
{
/** The rest of a set, from a bar of one of its items. What came before is taken out, and so is what had begun by
    then, except for curves, which go on from the value they have there. `heardBars` is how long the item has been
    playing, which is more than the difference of bars if it was looped. */
plan::SetPlan restOf (const plan::SetPlan&, int item, double bar, double heardBars);
}
