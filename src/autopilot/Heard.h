#pragma once

#include "autopilot/Autopilot.h"
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace aidj::autopilot
{
/** "Artist - Title" without "(Extended Mix)", "- Instrumental" and the like, or nothing if there is no title. */
std::string songOf (const Track&);

/** What the audience has heard or is about to: the plan, and before it what the history says about tonight.
    The session takes the past off a plan now and then, so the plan alone isn't enough. */
class Heard
{
public:
    Heard (const plan::SetPlan&, const library::Library&, const TrackSource&, std::int64_t now);

    /** How many tracks ago, 1 for the last one, 0 for never. */
    int track (TrackId) const;
    int artist (const Track&) const;
    /** The same song, whatever the mix. */
    int song (const Track&) const;

    int count() const                               { return total; }
    std::span<const float> energies() const         { return levels; }      // oldest first
    std::span<const std::string> styles() const     { return manners; }     // of the mixes, oldest first

private:
    void add (const Track&);

    int total = 0;
    std::unordered_map<TrackId, int> tracks;        // to their place, from 1
    std::unordered_map<std::string, int> artists, songs;
    std::vector<float> levels;
    std::vector<std::string> manners;
};
}
