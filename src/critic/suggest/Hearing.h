#pragma once

#include "critic/Suggest.h"

namespace spritz::critic
{
/** Puts suggestions into the plan and listens to them there, several at a time. */
class Hearing
{
public:
    /** `plan` ends with the item `from`. */
    Hearing (plan::SetPlan plan, int from, TrackId to, const Sources&);

    /** Writes the lanes of the style. False if the style can't be done there. */
    bool complete (Suggested&) const;

    /** Fills in the reports. */
    Status listen (const std::vector<Suggested*>&, const std::function<bool (double)>& keepGoing) const;

private:
    plan::SetPlan planWith (const Suggested&) const;

    plan::SetPlan plan;
    int from, next, mix;                        // ids
    TrackId to;
    const Sources& sources;
};
}
