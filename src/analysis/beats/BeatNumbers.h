#pragma once

#include "analysis/beats/BeatLine.h"

namespace aidj::analysis
{
/** Counts through beats as they were heard, of which some are missing and some are too many. Those that
    fall between two others are dropped, gaps are counted through at the tempo around them. The first
    one kept has number 0. */
std::vector<HeardBeat> numberBeats (std::span<const HeardBeat> heard);
}
