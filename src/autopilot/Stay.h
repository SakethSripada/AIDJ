#pragma once

#include "autopilot/Autopilot.h"

namespace spritz::autopilot
{
/** When an item should give way to the next, in bars of its track. */
struct Leaving
{
    double aim = 0;                                 // where the next one should have taken over
    double earliest = 0, latest = 0;                // for the start of the mix
};

/** Leaves after the best part, not after the last one: at the end of a section, near the time that suits the
    track. Nothing if the item is over by `earliestBar`. */
std::optional<Leaving> whenToLeave (const plan::SetPlan&, const plan::Item&, const Track&, const Wish&, double earliestBar);

/** Where an item ends by itself. For those of the autopilot that is the end of the track, as the `outBar` they
    have only says when they should be over; see keepShort(). */
double endOf (const plan::Item&, const TrackAnalysis&);

/** Lets the item end soon after the place where it should be left. Whoever watches how much is planned then asks
    for the next track in time for that place, and not in time for the end of the recording. */
void keepShort (const plan::SetPlan& planWithIt, plan::Item&, const Track&, const Wish&);
}
