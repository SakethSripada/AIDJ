#pragma once

#include "library/Fit.h"
#include "plan/SetPlan.h"

/** library::weigh for tracks that are in a set, where one may be transposed or counted at half its tempo. */
namespace spritz::autopilot
{
/** Beyond this nobody stretches a track by choice. The new one keeps its own tempo and the old one leaves first. */
inline constexpr double farthestStretch = 0.08;

/** Whether plan::compile accepts it, and there is enough of it to be worth playing. */
bool isPlayable (const Track&);

/** The bars that can be heard. */
double barsOf (const TrackAnalysis&);

library::Side sideAs (const Track&, double tempoRatio = 1, int semitones = 0);

/** library::weigh, but half and double tempo only count if they bring the tempos together. Otherwise the next
    track is played as it is, and `octave` is 1. */
library::FitParts weighInSet (const library::Side& current, const library::Side& next);

/** How well the two sound together, 0 to 1, without a view on energy or artists. */
double harmonyOf (const library::FitParts&);

/** How far apart two tracks are in tempo and key. Up to 1 they can be mixed without tricks. */
double distanceOf (const library::FitParts&);
}
