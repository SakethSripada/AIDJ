#pragma once

#include "plan/Compile.h"
#include "plan/SetPlan.h"
#include <string>
#include <vector>

/** What is different between two plans, thing by thing. Histories, conflicts and the fence are worked out from it. */
namespace spritz::control
{
struct Change
{
    std::string object;                         // "x7"
    std::string field;                          // "len", "out.vocals"; empty if the whole thing is new or gone
    std::string text;                           // "x7 len 16 > 32"

    /** Where it is first heard: at a bar of the track, or for a mix from its start, and so many beats after that. */
    double fromBar = 0, laterBeats = 0;
    bool isNew = false, isGone = false;
};

std::vector<Change> changesBetween (const plan::SetPlan& before, const plan::SetPlan& after);

/** The texts, and only how many there are of the rest if they are more than a glance can take. */
std::string listChanges (const std::vector<Change>&, std::size_t most = 12);

/** What two people have both changed, by name: "x7.len". One who removes a thing collides with any change to it. */
std::vector<std::string> collisions (const std::vector<Change>& ours, const std::vector<Change>& theirs);

/** Which beat of the set a place in the plan has, if that is in the timeline. */
std::optional<double> beatOf (const plan::Timeline&, int item, double barOfTrack);

/** A change that comes too late, because the music there has been decided. */
struct Late
{
    std::string object, field;
    double beat = 0;                            // of the set, where it would have been heard
};

/** What the second plan changes before `fenceBeat`. The timeline is that of the first. */
std::vector<Late> tooLate (const plan::SetPlan& before, const plan::SetPlan& after, const plan::Timeline&, double fenceBeat);

/** "x7.at = 65 is before the fence, bar 73 of i7; the first phrase that is free is 81" */
std::string explain (const Late&, const plan::SetPlan& after, const plan::Timeline&, const TrackSource&, double fenceBeat);

/** Moves mixes that begin too early to the next phrase that is free, and says so in notices. */
void shiftLateMixes (const plan::SetPlan& before, plan::SetPlan& after, const plan::Timeline&, const TrackSource&, double fenceBeat,
                     std::vector<std::string>& notices);
}
