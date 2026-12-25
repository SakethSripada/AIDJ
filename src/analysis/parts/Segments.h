#pragma once

#include "analysis/parts/BarFeatures.h"

namespace spritz::analysis
{
/** The bars at which the music changes, from 0 to the number of bars, both included.

    Finds the cut into stretches that are even in themselves. A stretch of 8, 16 or 32 bars is what
    dance music is made of, so any other length needs stronger evidence. */
std::vector<int> findSegments (const std::vector<BarFeatures>&, const std::vector<float>& vocalActivity);

/** The bars at which a phrase starts: every 8 from the start of each segment. */
std::vector<int> phrasesIn (const std::vector<int>& segments);
}
