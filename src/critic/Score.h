#pragma once

#include "critic/checks/Checks.h"

namespace spritz::critic
{
/** From 1 to 10 for each bar of the scene, on the scale of TrackAnalysis::barEnergy. */
std::vector<float> energyOf (const Heard&);

/** 0 to 100. Each aspect of a mix is as good as the worst that was found about it, and one that is really bad
    isn't made up for by others. */
float scoreOf (const std::vector<Judged>&);
}
