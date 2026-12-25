#pragma once

#include "dsp/devices/CommonParameters.h"
#include <array>

namespace spritz::dsp::crush
{
enum Parameter : std::size_t
{
    drive, bits, scale, dither, rate, jitter, smooth, cleanInput, followNotes, highCut, mix, output, bypass, numParameters
};

enum class Steps { even, logarithmic };
inline constexpr std::string_view stepNames[] { "Even", "Logarithmic" };

inline constexpr float highCutOff = 20000, fullRate = 48000;

inline constexpr std::array<ParameterInfo, numParameters> table
{{
    { "drive", "Drive", 0, 36, 0, Unit::decibels, Scale::linear, {}, "Pushes the sound against the top of the range, where it clips hard." },
    { "bits", "Bits", 1, 16, 8, Unit::none, Scale::linear, {}, "How finely the level is stepped; few bits add a noise that follows the sound." },
    common::choice ("scale", "Steps", stepNames, 0, "Even steps swallow quiet sound at few bits; logarithmic ones keep it, as old telephones and samplers did."),
    { "dither", "Dither", 0, 100, 0, Unit::percent, Scale::linear, {}, "Turns the buzz of coarse steps into steady hiss. Silence stays silent." },
    { "rate", "Rate", 200, fullRate, 12000, Unit::hertz, Scale::logarithmic, {}, "How often the sound is sampled; low rates add false, ringing overtones. Off at 48 kHz." },
    { "jitter", "Jitter", 0, 100, 0, Unit::percent, Scale::linear, {}, "Makes the sampling uneven, which roughens the overtones into noise." },
    { "smooth", "Smooth", 0, 100, 100, Unit::percent, Scale::linear, {}, "At 100 only the overtones of the chosen rate are added; lower values let in harsher ones." },
    common::toggle ("cleanInput", "Clean Input", false, "Takes out what is too high for the rate first: duller, without tones below the ones played."),
    common::toggle ("followNotes", "Follow Notes", false, "Moves the rate with the notes the device receives, from middle C, so that the overtones stay in tune."),
    { "highCut", "High Cut", 500, highCutOff, highCutOff, Unit::hertz, Scale::logarithmic, {}, "Darkens the result; off at 20 kHz." },
    common::mix, common::output, common::bypass
}};
}
