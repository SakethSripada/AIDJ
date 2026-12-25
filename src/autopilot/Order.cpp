#include "autopilot/Order.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <random>
#include <utility>

namespace spritz::autopilot
{
namespace
{
/** The standard's distributions differ between libraries, and the answer should not. */
class Dice
{
public:
    explicit Dice (std::uint32_t seed) : random (seed) {}
    std::size_t below (std::size_t limit)       { return (std::size_t) (((std::uint64_t) random() * limit) >> 32); }
    double fraction()                           { return random() * 0x1p-32; }

private:
    std::mt19937 random;
};

/** From each place to the best one next, as a start that is far better than chance. */
std::vector<int> greedy (const OrderProblem& p, int first)
{
    std::vector<int> order { first };
    std::vector<bool> isUsed (p.count);
    isUsed[(std::size_t) first] = true;

    while (order.size() < p.count)
    {
        int best = -1;
        float least = std::numeric_limits<float>::infinity();
        for (std::size_t i = 0; i < p.count; ++i)
        {
            const float cost = p.steps[(std::size_t) order.back() * p.count + i] + p.places[i * p.count + order.size()];
            if (! isUsed[i] && cost < least) { least = cost; best = (int) i; }
        }
        order.push_back (best);
        isUsed[(std::size_t) best] = true;
    }

    return order;
}
}

double OrderProblem::costOf (const std::vector<int>& order) const
{
    float sum = 0;
    for (std::size_t i = 0; i < order.size(); ++i)
    {
        const auto here = (std::size_t) order[i];
        sum += places[here * count + i];
        if (i > 0) sum += steps[(std::size_t) order[i - 1] * count + here];
    }
    if (kinds.empty()) return sum;

    const float near = std::clamp ((float) count / 4, 2.0f, 12.0f);
    std::vector<int> seen (count + 1, -1);
    for (int i = 0; i < (int) order.size(); ++i)
    {
        const int kind = kinds[(std::size_t) order[(std::size_t) i]];
        if (kind == 0) continue;
        const int before = std::exchange (seen[(std::size_t) kind], i);
        if (before >= 0) sum += 8 * std::max (0.0f, 1 - (float) (i - before) / near);
    }
    return sum;
}

std::vector<int> findOrder (const OrderProblem& p, std::uint32_t seed, const std::function<bool (double)>& keepGoing)
{
    if (p.count == 0) return {};
    std::vector<int> best (p.count);
    std::iota (best.begin(), best.end(), 0);
    if (p.count == 1) return best;

    // Simulated annealing. Worse orders are accepted now and then, less and less often, to get out of dead ends.
    constexpr int starts = 3;
    constexpr double hot = 0.5, cold = 0.01;
    const auto rounds = std::clamp<std::size_t> (p.count * 4000, 20000, 600000);
    double least = p.costOf (best);
    Dice dice (seed);

    for (int start = 0; start < starts; ++start)
    {
        // Begins with one of those that like it best at the start.
        std::vector<int> firsts (p.count);
        std::iota (firsts.begin(), firsts.end(), 0);
        std::stable_sort (firsts.begin(), firsts.end(), [&] (int a, int b) { return p.places[(std::size_t) a * p.count] < p.places[(std::size_t) b * p.count]; });
        auto order = greedy (p, firsts[(std::size_t) start % p.count]);
        double cost = p.costOf (order);
        if (cost < least) { least = cost; best = order; }
        std::vector<int> trial;

        for (std::size_t round = 0; round < rounds; ++round)
        {
            if (round % 4096 == 0 && keepGoing != nullptr && ! keepGoing (((double) start + (double) round / (double) rounds) / starts)) return {};

            const auto at = [&] (std::size_t place) { return trial.begin() + (std::ptrdiff_t) place; };
            trial = order;
            const auto a = dice.below (p.count), b = dice.below (p.count);
            const auto from = std::min (a, b), to = std::max (a, b);

            switch (dice.below (3))
            {
                case 0:     std::swap (trial[a], trial[b]); break;
                case 1:     std::reverse (at (from), at (to + 1)); break;
                default:                                // a few in a row move somewhere else
                {
                    const auto length = 1 + dice.below (std::min<std::size_t> (4, p.count - 1));
                    if (to - from >= length)
                    {
                        if (a < b)  std::rotate (at (from), at (from + length), at (to + 1));
                        else        std::rotate (at (from), at (to + 1 - length), at (to + 1));
                    }
                }
            }

            const double heat = hot * std::pow (cold / hot, (double) round / (double) rounds);
            const double changed = p.costOf (trial);
            if (changed > cost && dice.fraction() >= std::exp ((cost - changed) / heat)) continue;
            order.swap (trial);
            cost = changed;
            if (cost < least - 1.0e-6) { least = cost; best = order; }
        }
    }

    return best;
}
}
