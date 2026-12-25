#include "BeatNumbers.h"
#include <algorithm>
#include <cmath>

namespace spritz::analysis
{
namespace
{
constexpr double shortest = 0.25, longest = 1.2;        // seconds between beats

/** The time between beats that fills the most of the track. Fills and breakdowns are often heard at twice or
    half the tempo, in many short gaps or few long ones, so neither the median nor the mean will do. Between
    two that fill it equally, the one nearer to what people tap wins. */
double usualPeriod (std::span<const HeardBeat> heard)
{
    constexpr double width = 0.03;                      // as a part of the period
    std::vector<double> gaps;
    for (std::size_t i = 1; i < heard.size(); ++i)
        if (const double gap = heard[i].seconds - heard[i - 1].seconds; gap > shortest && gap < longest) gaps.push_back (gap);
    std::sort (gaps.begin(), gaps.end());

    double best = 0, most = 0, sum = 0;
    for (std::size_t from = 0, to = 0; to < gaps.size(); ++to)
    {
        for (sum += gaps[to]; gaps[to] > gaps[from] * (1 + 2 * width); ++from) sum -= gaps[from];
        const double period = gaps[(from + to) / 2], octaves = std::log2 (period / 0.48);
        if (const double fills = sum * std::exp (-0.5 * octaves * octaves); fills > most) { most = fills; best = period; }
    }

    return best;
}

/** Counts from the first beat of a list, up in steps of `direction`, which is also the way time goes. */
template <class Iterator>
void countFrom (Iterator beat, Iterator end, double usual, int direction, std::vector<HeardBeat>& result)
{
    constexpr double mostChange = 1.45;                 // of the tempo in a track; more is a run of false beats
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
            period = std::clamp (0.8 * period + 0.2 * found, usual / mostChange, usual * mostChange);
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

CommonLine findCommonLine (std::span<const HeardBeat> heard)
{
    constexpr double near = 0.03, widest = 0.012, binWidth = 0.005;
    CommonLine best;
    const double usual = usualPeriod (heard);
    if (usual <= 0 || heard.size() < 32) return best;

    const double from = heard.front().seconds, length = heard.back().seconds - from;
    const double step = near / 2 * usual / length;
    double most = 0;

    for (double period = usual * (1 - widest); period <= usual * (1 + widest); period += step)
    {
        const auto bins = (std::size_t) std::ceil (period / binWidth), width = (std::size_t) std::lround (near / binWidth);
        std::vector<double> phases (bins);
        for (auto& b : heard) phases[std::min (bins - 1, (std::size_t) (std::fmod (b.seconds - from, period) / period * (double) bins))] += b.weight;

        for (std::size_t i = 0; i < bins; ++i)
        {
            double sum = 0;
            for (std::size_t k = 0; k <= 2 * width; ++k) sum += phases[(i + k) % bins];
            if (sum > most) { most = sum; best.line = { from + period * std::fmod (((double) (i + width) + 0.5) / (double) bins, 1.0), period }; }
        }
    }

    double around = 0, close = 0;

    // One beat for each number: the one that is closest.
    for (auto& b : heard)
    {
        const double place = 2 * (b.seconds - best.line.start) / best.line.period;
        if (std::abs (place - std::round (place)) * best.line.period / 2 < 1.5 * near) best.agreement += 1.0 / (double) heard.size();

        const double number = std::round (place / 2), away = std::abs (b.seconds - best.line.at (number));
        around += away < 3 * near;
        close += away < near;
        if (away > 1.5 * near) continue;
        const HeardBeat numbered { number, b.seconds, b.weight };
        if (best.beats.empty() || best.beats.back().number < number) best.beats.push_back (numbered);
        else if (away < std::abs (best.beats.back().seconds - best.line.at (number))) best.beats.back() = numbered;
    }

    best.tightness = close / std::max (around, 1.0);
    best.share = (double) best.beats.size() * best.line.period / (length + best.line.period);
    return best;
}
}
