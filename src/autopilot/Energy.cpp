#include "autopilot/Energy.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <numeric>

namespace spritz::autopilot
{
double waveAfter (std::span<const float> heard, std::uint32_t seed)
{
    if (heard.empty()) return 5;

    const auto recent = heard.last (std::min<std::size_t> (heard.size(), 10));
    const double level = std::accumulate (recent.begin(), recent.end(), 0.0) / (double) recent.size();

    // The rest and the climb add up to nothing, so that the level stays.
    constexpr double rest = -1.5;
    constexpr std::array climb { -0.5, 0.1, 0.7, 1.2 };
    constexpr double isRest = rest * 0.6;

    std::size_t since = 0;                          // tracks since the last rest
    while (since < recent.size() && recent[recent.size() - 1 - since] > level + isRest) ++since;

    // Waves of the same length would soon be a pattern.
    const std::size_t length = climb.size() + (seed + heard.size() / 5) % 2;
    if (since >= length) return std::clamp (level + rest, 1.0, 10.0);
    return std::clamp (level + climb[std::min (since, climb.size() - 1)], 1.0, 10.0);
}

std::vector<double> arcOver (std::vector<float> energies)
{
    const auto count = energies.size();
    std::vector<double> shape (count), result (count);
    const double waves = std::round ((double) count / 6);

    for (std::size_t i = 0; i < count; ++i)
    {
        const double x = count > 1 ? (double) i / (double) (count - 1) : 0;
        const double arc = x < 0.75 ? 0.25 + x : 1 - (x - 0.75) * 1.4;
        shape[i] = arc - 0.18 * std::cos (2 * std::numbers::pi * waves * x);
    }

    std::vector<std::size_t> places (count);
    std::iota (places.begin(), places.end(), 0u);
    std::stable_sort (places.begin(), places.end(), [&] (auto a, auto b) { return shape[a] < shape[b]; });
    std::sort (energies.begin(), energies.end());
    for (std::size_t i = 0; i < count; ++i) result[places[i]] = energies[i];
    return result;
}

std::vector<double> spread (std::span<const float> curve, std::size_t count)
{
    std::vector<double> result (count, curve.empty() ? 5.0 : (double) curve.front());
    if (curve.size() < 2 || count < 2) return result;

    for (std::size_t i = 0; i < count; ++i)
    {
        const double place = (double) i * (double) (curve.size() - 1) / (double) (count - 1);
        const auto before = std::min ((std::size_t) place, curve.size() - 2);
        result[i] = std::lerp ((double) curve[before], (double) curve[before + 1], place - (double) before);
    }

    return result;
}
}
