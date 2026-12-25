#pragma once

#include "autopilot/Heard.h"
#include "library/Fit.h"

namespace spritz::autopilot
{
struct Candidate
{
    TrackRef track;
    library::FitParts fit;                          // to the last track; as it is by default if there is none
    int rank = 0;                                   // lower ones first, however well others fit; see Choice.cpp
    double worth = 0;                               // 0 to about 1
    std::string why;                                // what speaks for it besides the fit
};

/** What to choose from: the pool, or everything, as far as it can be played, and the wishes. */
struct Offer
{
    std::vector<TrackRef> tracks, requested;
};
Offer offerOf (const library::Library&, const TrackSource&, const Wish&);

/** The best tracks to come next, best first. `last` is the item they have to follow, null at the start. */
std::vector<Candidate> choose (const Offer&, const Heard&, const plan::Item* last, const Track* lastTrack, const Wish&, std::size_t count);
}
