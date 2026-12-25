#pragma once

#include "dsp/Processor.h"
#include "dsp/devices/timegate/TimeGatePattern.h"
#include <array>

namespace spritz::dsp::timegate
{
enum Parameter : std::size_t
{
    slot, noteControl, length, speed, quantize, timeMix, volumeMix, fade, smooth, lowCut, highCut, mix, output, bypass,
    numParameters
};

inline constexpr std::string_view switchNames[] { "Off", "On" };

inline constexpr std::string_view lengthNames[] { "1/4 Bar", "1/2 Bar", "1 Bar", "2 Bars", "4 Bars", "8 Bars" };
inline constexpr double lengthBeats[] { 1, 2, 4, 8, 16, 32 };

inline constexpr std::string_view speedNames[] { "1/4", "1/2", "2/3", "1" };
inline constexpr double speeds[] { 0.25, 0.5, 2.0 / 3.0, 1.0 };

/** The last choice waits for the start of the pattern. */
inline constexpr std::string_view quantizeNames[] { "Off", "1/16", "1/8", "1/4", "1/2", "1 Bar", "Pattern" };
inline constexpr double quantizeBeats[] { 0, 0.25, 0.5, 1, 2, 4, 0 };
inline constexpr int quantizeToPattern = 6;

/** Notes from C2 upward pick slots. */
inline constexpr int firstSlotNote = 36;

inline constexpr float lowCutOff = 20, highCutOff = 20000;

inline constexpr std::array<ParameterInfo, numParameters> table
{{
    { "pattern", "Pattern", 1, (float) numSlots, 1, Unit::none, Scale::linear, {}, "Which slot shapes the time and volume." },
    { "noteControl", "Note Control", 0, 1, 0, Unit::none, Scale::linear, switchNames, "Lets notes from C2 up pick the pattern while they are held." },
    { "length", "Length", 0, 5, 2, Unit::none, Scale::linear, lengthNames, "How much of the song one pattern covers." },
    { "speed", "Speed", 0, 3, 1, Unit::none, Scale::linear, speedNames, "Slows the sound down and lowers its pitch: 1/2 is half-time, an octave down." },
    ParameterInfo { "quantize", "Quantize", 0, 6, 0, Unit::none, Scale::linear, quantizeNames, "Makes a new pattern wait for the next step of this size." }.storedAs ("quantise"),
    { "timeMix", "Time Mix", 0, 100, 100, Unit::percent, Scale::linear, {}, "Balance between the original timing and the reshaped timing." },
    { "volumeMix", "Volume Mix", 0, 100, 100, Unit::percent, Scale::linear, {}, "How strongly the pattern's volume curve is applied." },
    { "fade", "Fade", 0.2f, 50, 5, Unit::milliseconds, Scale::logarithmic, {}, "Length of the crossfade where the time jumps; short is punchy, long is soft." },
    { "smooth", "Smooth", 0, 100, 29, Unit::percent, Scale::linear, {}, "Softens sudden volume changes, from a hard chop to a gentle swell." },
    { "lowCut", "Low Cut", lowCutOff, 2000, lowCutOff, Unit::hertz, Scale::logarithmic, {}, "Removes low end from the effect; off at 20 Hz." },
    { "highCut", "High Cut", 500, highCutOff, highCutOff, Unit::hertz, Scale::logarithmic, {}, "Removes high end from the effect; off at 20 kHz." },
    { "mix", "Mix", 0, 100, 100, Unit::percent, Scale::linear, {}, "Balance between the original sound and the effect." },
    { "output", "Output", -24, 24, 0, Unit::decibels, Scale::linear, {}, "Level of the whole effect." },
    { "bypass", "Bypass", 0, 1, 0, Unit::none, Scale::linear, switchNames, "Passes the sound through unchanged." },
}};
}
