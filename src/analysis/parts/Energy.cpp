#include "analysis/parts/Energy.h"

#include <algorithm>
#include <cmath>

namespace spritz::analysis
{
namespace
{
/** What the loud bars reach, without the one or two that stick out. */
template <class Get>
float loudLevel (const std::vector<BarFeatures>& bars, Get get)
{
    std::vector<float> values;
    for (const auto& bar : bars) values.push_back (get (bar));
    const auto at = values.begin() + (std::ptrdiff_t) (0.85 * (double) (values.size() - 1));
    std::nth_element (values.begin(), at, values.end());
    return *at;
}

float part (float value, float none, float all)     { return std::clamp ((value - none) / (all - none), 0.0f, 1.0f); }
}

float energyAt (float trackEnergy, float distance)
{
    // The first few dB matter most: a verse is hardly quieter than the drop.
    const float lost = 0.8f * (1 - std::exp (-std::max (distance, 0.0f) / 5));
    return 1 + (trackEnergy - 1) * (1 - lost);
}

Energy measureEnergy (const std::vector<BarFeatures>& bars, double bpm)
{
    Energy energy;
    if (bars.empty()) return energy;

    const float loudness = loudLevel (bars, [] (auto& b) { return b.loudness; }), low = loudLevel (bars, [] (auto& b) { return b.low; }),
                middle = loudLevel (bars, [] (auto& b) { return b.middle; }), high = loudLevel (bars, [] (auto& b) { return b.high; }),
                busy = loudLevel (bars, [] (auto& b) { return b.busy; });

    for (const auto& bar : bars)
    {
        const float distance = std::max (loudness - bar.loudness, -1.0f) + std::max (middle - bar.middle, -1.0f)
                             + 0.15f * std::clamp (low - bar.low, 0.0f, 20.0f) + 0.1f * std::clamp (high - bar.high, -3.0f, 15.0f);
        energy.distance.push_back (std::max (distance, 0.0f));
    }

    energy.track = 1 + 9 * (0.30f * part (loudness, -24, -9) + 0.25f * part ((float) bpm, 60, 150) + 0.20f * part (low - loudness, -14, -3)
                            + 0.10f * part (high - loudness, -32, -16) + 0.15f * part (busy, 1, 7));
    for (const float distance : energy.distance) energy.bars.push_back (energyAt (energy.track, distance));
    return energy;
}
}
