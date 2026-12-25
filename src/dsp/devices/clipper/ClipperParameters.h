#pragma once

#include "dsp/devices/CommonParameters.h"

namespace spritz::dsp
{
struct ClipperParameters
{
    enum Index { input, ceiling, knee, levelMatch, strict, quality, bands, lowSplit, highSplit, mix, output, bypass, count };

    static constexpr std::string_view qualities[] { "1x", "4x", "8x", "16x" };
    static constexpr int factors[] { 1, 4, 8, 16 };
    static constexpr std::string_view bandCounts[] { "1", "2", "3" };

    static constexpr ParameterInfo table[]
    {
        { "input", "Input", -12, 36, 0, Unit::decibels, Scale::linear, {},
          "Pushes the sound into the ceiling. More cuts deeper into the peaks." },
        { "ceiling", "Ceiling", -24, 0, 0, Unit::decibels, Scale::linear, {},
          "Peaks are cut off at this level." },
        { "knee", "Knee", 0, 100, 20, Unit::percent, Scale::linear, {},
          "Rounds the corner. At 0% peaks are cut flat, which is loudest and hardest. Higher begins earlier and sounds softer." },
        common::toggle ("levelMatch", "Level Match", false,
                        "Turns the result down by as much as Input turns it up, so that you hear only what the cutting does. The ceiling comes down with it."),
        common::toggle ("strict", "Strict", false,
                        "Lets no sample pass the ceiling. Without it short peaks reach a little over, and with it hard clipping sounds slightly rougher."),
        common::choice ("quality", "Oversampling", qualities, 2,
                        "Higher removes more of the harsh tones that hard cutting adds between harmonics, and takes more computing.", false),
        common::choice ("bands", "Bands", bandCounts, 0,
                        "Cuts lows and highs separately before the whole, so that a loud kick doesn't chop the hats.", false),
        { "lowSplit", "Low Split", 40, 1000, 150, Unit::hertz, Scale::logarithmic, {},
          "Where the lowest band ends, with two bands or three." },
        { "highSplit", "High Split", 1200, 12000, 3000, Unit::hertz, Scale::logarithmic, {},
          "Where the highest band begins, with three bands." },
        common::mix,
        { "output", "Output", -24, 24, 0, Unit::decibels, Scale::linear, {}, "Level after the ceiling." },
        common::bypass
    };

    static_assert (std::size (table) == count);
};
}
