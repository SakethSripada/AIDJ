#pragma once

#include "autopilot/Heard.h"
#include "autopilot/Stay.h"
#include "library/Fit.h"

namespace spritz::autopilot
{
/** Appends a step to a plan. */
void append (plan::SetPlan&, Step);

/** The start of a set. Most intros are there to be mixed over, so a long one is entered in its last 16 bars. */
Step openWith (const plan::SetPlan&, const Track&);

/** Finds the mix from the last item of a plan to a track. The critic's suggestions come first; when it has
    none that is any good, plain ones that work between any two tracks. */
class Handover
{
public:
    Handover (const critic::Sources&, const Autopilot::Suggester&, std::span<const std::string> styles);

    struct Found
    {
        Step step;
        double score = 0;                           // 0 to 100
    };

    /** `fit` is that of the last item's track and `next`. With `renders` the suggestions are listened to, which
        takes time. Fails only if the plan before it doesn't work either. */
    Result<Found> find (const plan::SetPlan&, const Track& next, const library::FitParts& fit, const Leaving&,
                        int renders = 0, const std::function<bool (double)>& keepGoing = {}) const;

private:
    double weariness (std::string_view style) const;
    Result<Found> plain (const plan::SetPlan& tail, const Track& next, const library::FitParts&, const Leaving&) const;

    const critic::Sources& sources;
    const Autopilot::Suggester& suggester;
    std::vector<std::string> recent;                // styles, the last one first
};
}
