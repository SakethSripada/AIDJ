#pragma once

#include "critic/Suggest.h"
#include "library/Library.h"

/** Plays on without an agent: chooses what comes next and how to get there. It only proposes changes to a
    plan; the session applies them. No model, no network, and the same answer for the same input. */
namespace spritz::autopilot
{
struct Wish
{
    /** Tracks it may choose from; empty means the whole library. */
    std::vector<TrackId> pool;
    std::vector<TrackId> requested;             // play these soon, in the order that suits
    /** The energy to aim for, 1 to 10, over the rest of the set; empty keeps the level with some waves.
        next() aims for the first value, arrange() for all of them, spread evenly. */
    std::vector<float> energy;
    double barsPerTrack = 0;                    // how long tracks stay; 0 for what suits them
    std::uint32_t seed = 1;
    std::int64_t now = 0;                       // Unix seconds, to know what was played tonight; 0 asks the clock
};

/** What to append to the plan. The ids are the plan's next two, so its nextId has to go up by 2. The item has an
    `outBar` soon after the place where it should be left, so that the plan runs out when it's time to go on. */
struct Step
{
    plan::Item item;
    plan::Mix mix;                              // into the item, or an empty one for the first
    std::string why;
};

class Autopilot
{
public:
    /** How ways from one track to the next are found, which is critic::suggest unless a test wants something else. */
    using Suggester = std::function<Result<std::vector<critic::Suggested>> (const critic::SuggestRequest&, const critic::Sources&, const std::function<bool (double)>&)>;

    Autopilot (const library::Library&, critic::Sources);
    Autopilot (const library::Library&, critic::Sources, Suggester);

    /** One more track after the last item. `earliestBar` as in SuggestRequest. Renders candidates if there are
        at least `seconds` to spend; without time it uses rules alone and answers within 50 ms. */
    Result<Step> next (const plan::SetPlan&, const Wish&, double earliestBar, double seconds) const;

    /** Orders tracks into a whole set that goes somewhere, and joins them. Tracks that can't be planned with,
        because they are missing or haven't been analyzed, are left out. At most 1000. */
    Result<plan::SetPlan> arrange (const std::vector<TrackId>&, const Wish&, const std::function<bool (double)>& keepGoing = {}) const;

    /** Always works: keeps the current track going by looping a phrase without vocals, for this many bars.
        `item` is the one to keep, or 0 for the last. Fails only without an item whose track exists. */
    static bool extend (plan::SetPlan&, const TrackSource&, double fromBar, double bars, int item = 0);

private:
    const library::Library& library;
    critic::Sources sources;
    Suggester suggester;
};
}
