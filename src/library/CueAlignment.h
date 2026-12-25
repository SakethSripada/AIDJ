#pragma once

#include "music/Track.h"

namespace spritz::library
{
/** Programs disagree by up to about 50 ms on where an MP3 or AAC file starts, because some play the silence that
    encoders add and some don't. So cues from another program can be late or early as a whole. The beats that both
    found tell by how much.

    Returns what has to be added to the other program's times, 0 if that can't be told or isn't worth it. */
double clockDifference (const BeatGrid& theirs, const BeatGrid& ours, double seconds);

/** Moves the cues and the other program's grid to where they belong. Needs both grids. */
void alignCues (Track&);
}
