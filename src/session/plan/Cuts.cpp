#include "Cuts.h"
#include <algorithm>

namespace spritz::session
{
namespace
{
plan::Curve restOf (const plan::Curve& curve, double bars)
{
    plan::Curve rest;
    rest.first = curve.valueAt (bars);
    for (auto step : curve.steps)
    {
        if (step.endBar <= bars) continue;
        step.startBar = std::max (0.0, step.startBar - bars);
        step.endBar -= bars;
        rest.steps.push_back (step);
    }
    return rest;
}
}

plan::SetPlan restOf (const plan::SetPlan& whole, int id, double bar, double heardBars)
{
    auto plan = whole;
    const auto first = std::find_if (plan.items.begin(), plan.items.end(), [id] (auto& i) { return i.id == id; });
    if (first == plan.items.end()) return plan;
    plan.items.erase (plan.items.begin(), first);

    auto& item = plan.items.front();
    item.inBar = bar;
    std::erase_if (item.loops, [bar] (auto& l) { return l.bar < bar; });
    std::erase_if (item.skips, [bar] (auto& s) { return s.fromBar < bar; });
    for (auto& lane : item.lanes) lane.curve = restOf (lane.curve, heardBars);

    const auto isOver = [&] (int over, double atBar) { return plan.item (over) == nullptr || (over == id && atBar < bar); };
    std::erase_if (plan.layers, [&] (auto& l) { return isOver (l.over, l.atBar); });
    std::erase_if (plan.hits, [&] (auto& h) { return isOver (h.over, h.atBar); });
    std::erase_if (plan.gestures, [&] (auto& g) { return isOver (g.over, g.atBar); });
    std::erase_if (plan.mixes, [&] (auto& m) { return plan.item (m.from) == nullptr || (m.from == id && m.atBar < bar); });
    plan.startBpm = 0;
    return plan;
}
}
