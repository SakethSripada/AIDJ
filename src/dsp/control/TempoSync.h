#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace spritz::dsp
{
/** Note lengths from 1/64 to 2/1, each as triplet, straight and dotted. Use the names as
    a parameter's choices. */
inline constexpr std::array<std::string_view, 24> noteLengthNames
{
    "1/64T", "1/64", "1/64D", "1/32T", "1/32", "1/32D", "1/16T", "1/16", "1/16D", "1/8T", "1/8", "1/8D",
    "1/4T",  "1/4",  "1/4D",  "1/2T",  "1/2",  "1/2D",  "1/1T",  "1/1",  "1/1D",  "2/1T", "2/1", "2/1D"
};

constexpr int noteLengthIndex (std::string_view name)
{
    for (std::size_t i = 0; i < noteLengthNames.size(); ++i)
        if (noteLengthNames[i] == name)
            return (int) i;

    return -1;
}

/** In quarter notes. */
constexpr double noteLengthBeats (int index)
{
    constexpr double variants[] { 2.0 / 3.0, 1.0, 1.5 };
    return (double) (1 << (index / 3)) / 16.0 * variants[index % 3];
}

/** Hosts can report no tempo at all while loading, so the tempo is kept in a sane range. */
inline double samplesPerBeat (double beatsPerMinute, double sampleRate)
{
    const double usable = std::isfinite (beatsPerMinute) ? std::clamp (beatsPerMinute, 10.0, 999.0) : 120.0;
    return sampleRate * 60.0 / usable;
}
}
