#include "plan/SetPlan.h"
#include <algorithm>

namespace spritz::plan
{
namespace
{
template <class List>
auto* withId (List& list, int id)
{
    const auto found = std::find_if (list.begin(), list.end(), [id] (const auto& x) { return x.id == id; });
    return found == list.end() ? nullptr : &*found;
}
}

const Item* SetPlan::item (int id) const    { return withId (items, id); }
Item* SetPlan::item (int id)                { return withId (items, id); }
const Mix* SetPlan::mix (int id) const      { return withId (mixes, id); }
Mix* SetPlan::mix (int id)                  { return withId (mixes, id); }

const Layer* SetPlan::layer (int id) const
{
    const auto found = std::find_if (layers.begin(), layers.end(), [id] (auto& l) { return l.id == id; });
    return found != layers.end() ? &*found : nullptr;
}

const Mix* SetPlan::mixInto (int id) const
{
    const auto found = std::find_if (mixes.begin(), mixes.end(), [id] (auto& m) { return m.to == id; });
    return found == mixes.end() ? nullptr : &*found;
}

const Mix* SetPlan::mixOutOf (int id) const
{
    const auto found = std::find_if (mixes.begin(), mixes.end(), [id] (auto& m) { return m.from == id; });
    return found == mixes.end() ? nullptr : &*found;
}

const Item* SetPlan::before (int id) const
{
    const auto* here = item (id);
    return here == nullptr || here == items.data() ? nullptr : here - 1;
}

const Item* SetPlan::after (int id) const
{
    const auto* here = item (id);
    return here == nullptr || here == items.data() + items.size() - 1 ? nullptr : here + 1;
}
}
