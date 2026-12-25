#pragma once

#include "dsp/devices/CommonParameters.h"

namespace spritz::dsp
{
struct LimiterParameters
{
    enum Index { gain, ceiling, lookahead, release, autoRelease, link, clipAmount, truePeak, matchLoudness, bypass, count };

    static constexpr ParameterInfo table[]
    {
        { "gain", "Gain", 0, 30, 0, Unit::decibels, Scale::linear, {},
          "Drives the sound into the limiter, making it louder." },
        { "ceiling", "Ceiling", -12, 0, -1, Unit::decibels, Scale::linear, {},
          "The level that no peak goes above." },
        { "lookahead", "Lookahead", 0.5f, 5, 1.5f, Unit::milliseconds, Scale::logarithmic, {},
          "How far ahead the limiter reacts. Longer is cleaner, shorter keeps transients sharper.", false },
        { "release", "Release", 5, 1000, 100, Unit::milliseconds, Scale::logarithmic, {},
          "How quickly the level recovers after a peak when Auto Release is off." },
        common::toggle ("autoRelease", "Auto Release", true,
                        "Recovers quickly after single peaks and slowly under steady limiting."),
        { "stereoLink", "Stereo Link", 0, 100, 100, Unit::percent, Scale::linear, {},
          "At 100% both sides are turned down together, which keeps the stereo image still." },
        { "clipAmount", "Soft Clip", 0, 100, 0, Unit::percent, Scale::linear, {},
          "Rounds off peaks before the limiter, for more loudness with less pumping." },
        common::toggle ("truePeak", "True Peak", true,
                        "Also catches peaks that appear between samples when the sound is played or encoded."),
        common::toggle ("matchLoudness", "Match Loudness", false,
                        "Turns the result down to the loudness of the input, to compare the two fairly."),
        common::bypass
    };

    static_assert (std::size (table) == count);
};
}
