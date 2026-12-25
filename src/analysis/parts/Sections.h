#pragma once

#include "analysis/parts/Activity.h"
#include "analysis/parts/Energy.h"
#include "music/TrackAnalysis.h"

namespace spritz::analysis
{
/** Says what each segment is for. A drop is only called one if there is good reason to: mixing into
    something that was wrongly called a drop does more harm than missing one. */
std::vector<Section> nameSegments (const std::vector<int>& segments, const std::vector<BarFeatures>&, const Energy&, const Activity&);
}
