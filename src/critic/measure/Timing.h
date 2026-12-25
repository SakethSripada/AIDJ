#pragma once

#include "critic/measure/Heard.h"

namespace spritz::critic
{
/** How far the beats of the new track are from those of the old one, by ear: from when sounds begin on both
    decks, not from what the grids say. */
struct BeatOffset
{
    double milliseconds = 0;                    // more than 0: the new one is late
    double likeness = 0;                        // 0 to 1, how much alike the two rhythms are there
    double startBeat = 0, endBeat = 0;          // of the mix, where it was measured
};

struct Timing
{
    std::optional<BeatOffset> offset;           // nothing if one of them has no rhythm to go by
    /** By how many beats the new track would have to move for the backbeats to meet; 0 if they do. */
    int backbeatShift = 0;
    double backbeatGain = 0;                    // how much more alike the rhythms would be then
};

Timing measureTiming (const Heard&);
}
