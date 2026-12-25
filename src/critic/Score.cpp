#include "critic/Score.h"
#include <algorithm>
#include <cmath>

namespace spritz::critic
{
namespace
{
/** What a track adds to a bar: the energy it has there by itself, less what the mix takes away. */
double energyOf (const Heard& heard, const Side& side, const SideLevels& levels, int bar)
{
    const auto own = Heard::mean (levels.own, bar * 4, bar * 4 + 4), left = Heard::mean (levels.heard, bar * 4, bar * 4 + 4);
    if (left.loudness <= 0) return 1;

    // Without knowing the track, by loudness alone: half a point for each dB, and 9 for a drop.
    const auto& known = side.analysis().barEnergy;
    const auto at = (std::ptrdiff_t) std::floor (side.trackBeatAt (heard.scene.start + heard.beatOf (bar * 4) + 2) / 4);
    constexpr double perDecibel = 0.5, bassIsWorth = 1.5;
    if (own.loudness <= 0 || at < 0 || at >= (std::ptrdiff_t) known.size()) return std::max (1.0, 9 + perDecibel * (toLufs (left.loudness) + 14));

    double energy = known[(std::size_t) at] + perDecibel * std::min (0.0, toDb (left.loudness / own.loudness));
    if (own.low > 0.25 * heard.usualLow) energy -= bassIsWorth * std::clamp (-toDb (left.low / own.low) / 12, 0.0, 1.0);
    return std::max (1.0, energy);
}
}

std::vector<float> energyOf (const Heard& heard)
{
    std::vector<float> result;
    for (int bar = 0; bar < heard.scene.bars(); ++bar)
    {
        const double a = energyOf (heard, heard.scene.out, heard.out, bar), b = energyOf (heard, heard.scene.in, heard.in, bar);
        result.push_back ((float) std::min (10.0, std::max (a, b) + 0.15 * (std::min (a, b) - 1)));
    }
    return result;
}

float scoreOf (const std::vector<Judged>& all)
{
    constexpr std::array<double, numAspects> weights { 0.2, 0.17, 0.13, 0.22, 0.13, 0.15 };
    std::array<double, numAspects> qualities;
    qualities.fill (1);

    double worst = 1;
    for (const auto& j : all)
        if (! j.finding.isIntended)
        {
            auto& q = qualities[(std::size_t) j.aspect];
            q = std::min (q, j.quality);
            worst = std::min (worst, j.quality);
        }

    double sum = 0;
    for (std::size_t i = 0; i < weights.size(); ++i) sum += weights[i] * qualities[i];
    return (float) (100 * sum * (0.5 + 0.5 * worst));
}
}
