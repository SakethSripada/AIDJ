#pragma once

#include "analysis/beats/BeatLine.h"

namespace spritz::analysis
{
/** Counts through beats as they were heard, of which some are missing and some are too many. Those that
    fall between two others are dropped, gaps are counted through at the tempo around them. The first
    one kept has number 0. */
std::vector<HeardBeat> numberBeats (std::span<const HeardBeat> heard);

/** The line that most beats are near, whatever the others do, and those beats, numbered by it. */
struct CommonLine
{
    BeatLine line;
    std::vector<HeardBeat> beats;
    double share = 0;                           // how many of the beats of the line were heard, 0 to 1
    double agreement = 0;                       // how many of the beats that were heard are on it or halfway between
    double tightness = 0;                       // how many of those around it are really near. Hands drift past it
};

CommonLine findCommonLine (std::span<const HeardBeat> heard);
}
