#include "Bars.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace spritz::analysis
{
namespace
{
struct Phases { int best = 0; double score = 0, lead = 0; };

/** Adds up what speaks for each of `length` ways to place the bars. */
Phases compare (std::span<const double> evidence, int length)
{
    std::array<double, 4> sums {};
    for (std::size_t i = 0; i < evidence.size(); ++i) sums[i % (std::size_t) length] += evidence[i];
    const auto end = sums.begin() + length, best = std::max_element (sums.begin(), end);
    double second = -1.0e30, all = 0;
    for (auto s = sums.begin(); s != end; ++s) { all += *s; if (s != best) second = std::max (second, *s); }

    // What speaks for this one, less what speaks for a bar line where there would be none.
    const double count = (double) evidence.size();
    return { (int) (best - sums.begin()), (2 * *best - all) / count, (*best - second) / count * length };
}
}

std::vector<double> evidenceAt (std::span<const float> odds, double framesPerSecond, std::span<const double> times)
{
    constexpr double surest = 5;
    std::vector<double> evidence;

    for (double seconds : times)
    {
        const std::int64_t frame = std::llround (seconds * framesPerSecond), count = (std::int64_t) odds.size();
        if (frame < 0 || frame >= count) { evidence.push_back (0); continue; }
        const auto from = std::max<std::int64_t> (frame - 1, 0), to = std::min<std::int64_t> (frame + 2, count);
        evidence.push_back (std::clamp ((double) *std::max_element (odds.begin() + from, odds.begin() + to), -surest, surest));
    }

    return evidence;
}

Bars findBars (std::span<const double> evidence, bool canBeWaltz)
{
    if (evidence.empty()) return {};
    constexpr double clearly = 0.12;                    // of the size of the evidence
    double size = 1.0e-9;
    for (double e : evidence) size += std::abs (e) / (double) evidence.size();

    const auto four = compare (evidence, 4), three = compare (evidence, 3);
    const bool isWaltz = canBeWaltz && three.score > four.score + clearly * size;
    const auto& found = isWaltz ? three : four;
    return { isWaltz ? 3 : 4, found.best, (float) std::clamp (found.lead / size, 0.0, 1.0) };
}
}
