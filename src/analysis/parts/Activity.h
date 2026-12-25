#pragma once

#include "analysis/parts/BarFeatures.h"

namespace spritz::analysis
{
using Activity = std::vector<std::vector<float>>;       // as TrackAnalysis::stemActivity, one row for each stem

/** From the level of each stem in each bar. */
Activity measureActivity (const Stems&, const BeatGrid&, int bars);

/** From the features of the bars. The vocals are left at 0, as they need a closer look. */
Activity estimateActivity (const std::vector<BarFeatures>&);

/** How much of the bars from `bar` on is above the level that counts as playing. */
float shareOfBars (const std::vector<float>& activity, int bar, int bars);
}
