#include "analysis/parts/Activity.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace spritz::analysis
{
namespace
{
/** The level that is reached in every tenth bar. */
float usualLevel (std::vector<float> levels)
{
    if (levels.empty()) return 0;
    const auto at = levels.begin() + (std::ptrdiff_t) (0.9 * (double) (levels.size() - 1));
    std::nth_element (levels.begin(), at, levels.end());
    return *at;
}

std::vector<float> relativeTo (float usual, std::vector<float> levels)
{
    for (auto& level : levels) level = usual > 0 ? std::clamp (level / usual, 0.0f, 1.0f) : 0.0f;
    return levels;
}

float amplitude (float decibels)        { return std::pow (10.0f, decibels / 20); }
}

Activity measureActivity (const Stems& stems, const BeatGrid& grid, int bars)
{
    Activity levels;

    for (const auto& stem : stems)
    {
        auto& row = levels.emplace_back ((std::size_t) bars);

        for (int bar = 0; bar < bars; ++bar)
        {
            const auto frameAt = [&] (int b) { return (std::size_t) std::clamp (grid.secondsAt (b * grid.beatsPerBar) * stem.sampleRate, 0.0, (double) stem.frames()); };
            const auto from = frameAt (bar), to = frameAt (bar + 1);
            double sum = 0;
            for (const auto& channel : stem.channels)
                for (auto n = from; n < to; ++n) sum += channel[n] * channel[n];
            row[(std::size_t) bar] = to > from ? (float) std::sqrt (sum / 2 / (double) (to - from)) : 0.0f;
        }
    }

    std::array<float, numStems> usual;
    std::ranges::transform (levels, usual.begin(), usualLevel);
    const float loudest = *std::ranges::max_element (usual);

    for (std::size_t s = 0; s < numStems; ++s)
    {
        // What leaks into the stem of an instrument that isn't there is a faint copy of the others. Measured
        // against itself it would count as that instrument at its usual level.
        const bool onlyLeaks = usual[s] < 0.08f * loudest;
        levels[s] = relativeTo (onlyLeaks ? 0.4f * loudest : usual[s], std::move (levels[s]));
    }

    return levels;
}

Activity estimateActivity (const std::vector<BarFeatures>& bars)
{
    std::vector<float> kick, highs, bass, melody;

    for (const auto& bar : bars)
    {
        kick.push_back (bar.kick * amplitude (bar.low));
        highs.push_back (bar.attacks);
        bass.push_back (amplitude (bar.bass));
        melody.push_back (amplitude (bar.tones));
    }

    // Drums are a kick or a hat, whichever is closer to its usual level. Below a third of it, it is
    // more likely that something else is heard.
    const auto kicks = relativeTo (usualLevel (kick), kick), hats = relativeTo (usualLevel (highs), highs);
    std::vector<float> drums (bars.size());
    for (std::size_t i = 0; i < bars.size(); ++i) drums[i] = std::clamp ((std::max (kicks[i], hats[i]) - 0.3f) / 0.7f, 0.0f, 1.0f);

    return { drums, relativeTo (usualLevel (bass), bass), relativeTo (usualLevel (melody), melody), std::vector<float> (bars.size()) };
}

float shareOfBars (const std::vector<float>& activity, int bar, int bars)
{
    constexpr float playing = 0.2f;
    const auto from = activity.begin() + bar;
    return bars == 0 ? 0 : (float) std::count_if (from, from + bars, [] (float a) { return a > playing; }) / (float) bars;
}
}
