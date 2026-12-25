#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace spritz::autopilot
{
/** The order in which to go through a number of things, when each step from one to another has a price and
    each thing would like to be at certain places. */
struct OrderProblem
{
    std::size_t count = 0;
    std::vector<float> steps;                       // [from * count + to]
    std::vector<float> places;                      // [thing * count + place]
    std::vector<int> kinds;                         // things of one kind stay far apart; 0 or none for those that are alone

    double costOf (const std::vector<int>& order) const;
};

/** A good order, not always the best: finding that would take forever from about 20 on. The same seed gives
    the same one. Empty if `keepGoing` stopped it. */
std::vector<int> findOrder (const OrderProblem&, std::uint32_t seed, const std::function<bool (double)>& keepGoing = {});
}
