#pragma once

#include "critic/Suggest.h"
#include "library/Library.h"

/** Plays on without an agent: chooses what comes next and how to get there. It only proposes changes to a
    plan; the session applies them. No model, no network, and the same answer for the same input. */
namespace aidj::autopilot
{
struct Wish
{
    /** Tracks it may choose from; empty means the whole library. */
    std::vector<TrackId> pool;
    std::vector<TrackId> requested;             // play these soon, in the order that suits
    /** The energy to aim for, 1 to 10, over the rest of the set; empty keeps the level with some waves. */
    std::vector<float> energy;
    double barsPerTrack = 0;                    // how long tracks stay; 0 for what suits them
    std::uint32_t seed = 1;
};

struct Step
{
    plan::Item item;
    plan::Mix mix;                              // into the item, or an empty one for the first
    std::string why;
};

class Autopilot
{
public:
    Autopilot (const library::Library&, critic::Sources);

    /** One more track after the last item. `earliestBar` as in SuggestRequest. Renders candidates if there are
        at least `seconds` to spend; without time it uses rules alone and answers within 50 ms. */
    Result<Step> next (const plan::SetPlan&, const Wish&, double earliestBar, double seconds) const;

    /** Orders tracks into a whole set that goes somewhere, and joins them. */
    Result<plan::SetPlan> arrange (const std::vector<TrackId>&, const Wish&, const std::function<bool (double)>& keepGoing = {}) const;

    /** Always works: keeps the current track going by looping a phrase without vocals, for this many bars. */
    static bool extend (plan::SetPlan&, const TrackSource&, double fromBar, double bars);

private:
    const library::Library& library;
    critic::Sources sources;
};
}
