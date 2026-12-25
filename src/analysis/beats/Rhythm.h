#pragma once

#include "analysis/beats/OnsetCurve.h"
#include "music/BeatGrid.h"

namespace spritz::analysis
{
/** What drums say about a grid that was found without the model, which tends to be right about the pulse
    and wrong about which part of it is the beat. */

/** By how much of a beat the grid has to move, 0 to 1, for the strongest attacks to be on it. All kinds
    count, as the kicks alone of a broken beat are off the beat as often as on it. */
double offsetToAttacks (const OnsetCurve&, const BeatGrid&, double from, double to);

/** 0.5, 1 or 2: how many times as many beats people would count, from how often the snare comes. It is on
    every second beat, whether that makes 87 or 174 BPM. */
double countingFromSnares (const OnsetCurve&, const BeatGrid&, double from, double to);
}
