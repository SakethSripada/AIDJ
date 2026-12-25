#pragma once

#include "dsp/devices/CommonParameters.h"

namespace spritz::dsp
{
inline constexpr std::string_view saturatorCurveNames[] { "Tanh", "Soft", "Arctan", "Tube", "Diode", "Clip", "Fold", "Tape" };
inline constexpr std::string_view saturatorQualityNames[] { "1x", "2x", "4x", "8x" };

struct SaturatorParameters
{
    enum Index
    {
        curve, drive, ceiling, softness, bias, tone, lowFrequency, highFrequency,
        quality, linearPhase, autoGain, strictCeiling, mix, output, bypass, count
    };

    enum Curve { tanh, soft, arctan, tube, diode, clip, fold, tape };

    static constexpr float lowFrequencyOff = 20, highFrequencyOff = 20000;

    static constexpr ParameterInfo table[]
    {
        common::choice ("curve", "Curve", saturatorCurveNames, tanh,
                        "The color of the distortion, from Tanh's smooth rounding to Clip's flat tops and Fold's metallic overtones."),
        { "drive", "Drive", 0, 48, 6, Unit::decibels, Scale::linear, {},
          "How hard the sound is pushed into the curve." },
        { "ceiling", "Ceiling", -24, 0, 0, Unit::decibels, Scale::linear, {},
          "The level at which the curve flattens out. Lower distorts quieter sounds." },
        { "softness", "Softness", 0, 100, 30, Unit::percent, Scale::linear, {},
          "Rounds the corner of the Clip curve. At 0% it is a hard clip." },
        { "bias", "Bias", 0, 100, 0, Unit::percent, Scale::linear, {},
          "Treats the two halves of the wave differently, which adds even harmonics and warmth." },
        { "tone", "Tone", -100, 100, 0, Unit::percent, Scale::linear, {},
          "Drives the highs harder than the lows, or the other way round, without changing the balance." },
        { "lowLimit", "Low Limit", lowFrequencyOff, 2000, lowFrequencyOff, Unit::hertz, Scale::logarithmic, {},
          "Sound below this frequency stays clean, which protects a sub. Off at the minimum." },
        { "highLimit", "High Limit", 200, highFrequencyOff, highFrequencyOff, Unit::hertz, Scale::logarithmic, {},
          "Sound above this frequency stays clean. Off at the maximum." },
        common::choice ("quality", "Oversampling", saturatorQualityNames, 2,
                        "Higher removes more of the harsh tones that distortion adds between harmonics. "
                        "At 4x, curves with sharp corners run at 8x.", false),
        common::choice ("linearPhase", "Linear Phase", common::offOn, 0,
                        "Keeps the timing of all frequencies exact, at the cost of more latency.", false),
        common::toggle ("autoGain", "Auto Gain", true, "Keeps the loudness about the same as the drive goes up."),
        common::toggle ("strictCeiling", "Strict Ceiling", false,
                        "Cuts off anything that still passes the ceiling at the very end, after the output level."),
        common::mix,
        common::output,
        common::bypass
    };

    static_assert (std::size (table) == count);
};
}
