#pragma once

#include "plan/SetPlan.h"
#include <set>
#include <string>
#include <vector>

namespace spritz::session
{
/** Two sets of changes to the same plan, put together. */
struct Merged
{
    plan::SetPlan plan;
    std::vector<std::string> conflicts;         // "x7.len": what both have changed, in different ways
};

/** What leads from `base` to `theirs` is done to `ours` as well, field by field. Taking back a change is the same
    with the plan after it as `base` and the one before it as `theirs`. The things named in `untouched`, such as
    "x7", stay as they are in `ours`. */
Merged merge (const plan::SetPlan& base, const plan::SetPlan& theirs, const plan::SetPlan& ours, const std::set<std::string>& untouched = {});

/** Every two neighbors have one mix, in order, and what lay on an item that is gone is gone too. */
void tidy (plan::SetPlan&, const TrackSource&);

/** Whether they would sound the same and read the same. How far the numbering has come doesn't count. */
bool areSame (const plan::SetPlan&, const plan::SetPlan&);
}
