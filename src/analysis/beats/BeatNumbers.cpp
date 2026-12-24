#include "BeatNumbers.h"
#include <algorithm>
#include <cmath>

namespace aidj::analysis
{
namespace
{
constexpr double shortest = 0.25, longest = 1.2;        // seconds between beats

double usualPeriod (std::span<const HeardBeat> heard)
{
    std::vector<double> gaps;
    for (std::size_t i = 1; i < heard.size(); ++i)
        if (const double gap = heard[i].seconds - heard[i - 1].seconds; gap > shortest && gap < longest) gaps.push_back (gap);

    if (gaps.empty()) return 0;
    const auto middle = gaps.begin() + (std::ptrdiff_t) (gaps.size() / 2);
    std::nth_element (gaps.begin(), middle, gaps.end());
    return *middle;
}

/** Counts from the first beat of a list, up in steps of `direction`, which is also the way time goes. */
template <class Iterator>
void countFrom (Iterator beat, Iterator end, double usual, int direction, std::vector<HeardBeat>& result)
{
    double period = usual, last = beat->seconds, number = 0;

    for (++beat; beat != end; ++beat)
    {
        const double gap = std::abs (beat->seconds - last);
        if (gap < 0.7 * period) continue;

        const double steps = std::max (1.0, std::round (gap / period));
        number += steps;
        last = beat->seconds;
        result.push_back ({ direction * number, beat->seconds, beat->weight });

        if (const double found = gap / steps; steps <= 2 && found > 0.7 * period && found < 1.4 * period)
            period = 0.8 * period + 0.2 * found;
    }
}
}

std::vector<HeardBeat> numberBeats (std::span<const HeardBeat> heard)
{
    const double usual = usualPeriod (heard);
    if (usual <= 0) return {};

    // Starts where the beats are regular and goes both ways from there.
    std::size_t start = 0;
    while (start + 1 < heard.size() && std::abs ((heard[start + 1].seconds - heard[start].seconds) / usual - 1.0) >= 0.12) ++start;
    if (start + 1 >= heard.size()) start = 0;

    std::vector<HeardBeat> earlier, result;
    const auto here = heard.begin() + (std::ptrdiff_t) start;
    countFrom (std::make_reverse_iterator (here + 1), heard.rend(), usual, -1, earlier);
    result.assign (earlier.rbegin(), earlier.rend());
    result.push_back ({ 0, here->seconds, here->weight });
    countFrom (here, heard.end(), usual, 1, result);

    const double first = result.front().number;
    for (auto& b : result) b.number -= first;
    return result;
}
}
