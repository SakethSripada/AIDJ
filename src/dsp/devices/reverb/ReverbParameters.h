#pragma once

#include "dsp/Processor.h"
#include "dsp/control/TempoSync.h"
#include <array>

namespace spritz::dsp::reverb
{
enum Parameter : std::size_t
{
    mode, decay, freeze, size, predelay, predelaySync, predelayNote, diffusion,
    lowDecay, lowFrequency, highDecay, highFrequency, modulationRate, modulationDepth, early,
    lowCut, highCut, width, duck, duckRelease, mix, output, bypass,
    numParameters
};

enum class Mode { room, hall, plate, ambient };

inline constexpr std::string_view switchNames[] { "Off", "On" };
inline constexpr std::string_view modeNames[] { "Room", "Hall", "Plate", "Ambient" };

inline constexpr float lowCutOff = 20, highCutOff = 20000;

inline constexpr std::array<ParameterInfo, numParameters> table
{{
    { "mode", "Mode", 0, 3, 1, Unit::none, Scale::linear, modeNames, "The kind of space: small and tight, large, bright and dense, or huge and drifting." },
    { "decay", "Decay", 0.1f, 30, 2, Unit::seconds, Scale::logarithmic, {}, "How long the tail takes to fade by 60 dB." },
    { "freeze", "Freeze", 0, 1, 0, Unit::none, Scale::linear, switchNames, "Holds the current tail for ever and ignores new sound." },
    { "size", "Size", 25, 200, 100, Unit::percent, Scale::logarithmic, {}, "How far apart the walls are; small sounds tight, large sounds spacious." },
    { "predelay", "Predelay", 0, 500, 15, Unit::milliseconds, Scale::linear, {}, "Gap between the dry sound and the reverb when predelay sync is off." },
    { "predelaySync", "Predelay Sync", 0, 1, 0, Unit::none, Scale::linear, switchNames, "Sets the predelay as a note length instead of milliseconds." },
    { "predelayNote", "Predelay Note", 0, 11, (float) noteLengthIndex ("1/64"), Unit::none, Scale::linear, std::span (noteLengthNames).first (12), "Gap between the dry sound and the reverb when predelay sync is on." },
    { "diffusion", "Diffusion", 0, 100, 80, Unit::percent, Scale::linear, {}, "Blends separate echoes at the start of the reverb into a smooth wash." },
    { "lowDecay", "Low Decay", 0.2f, 3, 1, Unit::ratio, Scale::logarithmic, {}, "Makes the low end ring longer or shorter than the rest." },
    { "lowFreq", "Low Frequency", 50, 1000, 250, Unit::hertz, Scale::logarithmic, {}, "Where the low end begins for Low Decay." },
    { "highDecay", "High Decay", 0.05f, 1, 0.5f, Unit::ratio, Scale::logarithmic, {}, "Makes the high end die away faster, as soft furnishings do." },
    { "highFreq", "High Frequency", 1000, 16000, 5000, Unit::hertz, Scale::logarithmic, {}, "Where the high end begins for High Decay." },
    { "modulationRate", "Mod Rate", 0.05f, 3, 0.5f, Unit::hertz, Scale::logarithmic, {}, "Speed of the slow movement inside the tail." },
    { "modulationDepth", "Mod Depth", 0, 100, 25, Unit::percent, Scale::linear, {}, "Amount of movement in the tail; more sounds lusher and less metallic." },
    { "early", "Early Level", 0, 100, 40, Unit::percent, Scale::linear, {}, "Level of the first reflections, which place the sound in a room." },
    { "lowCut", "Low Cut", lowCutOff, 1000, 80, Unit::hertz, Scale::logarithmic, {}, "Keeps low end out of the reverb; off at 20 Hz." },
    { "highCut", "High Cut", 1000, highCutOff, 12000, Unit::hertz, Scale::logarithmic, {}, "Keeps high end out of the reverb; off at 20 kHz." },
    { "width", "Width", 0, 150, 100, Unit::percent, Scale::linear, {}, "Narrows the reverb to mono or spreads it wider." },
    { "duck", "Duck", 0, 30, 0, Unit::decibels, Scale::linear, {}, "Turns the reverb down while the dry sound plays." },
    { "duckRelease", "Duck Release", 20, 1000, 200, Unit::milliseconds, Scale::logarithmic, {}, "How quickly the reverb comes back up after the dry sound stops." },
    { "mix", "Mix", 0, 100, 20, Unit::percent, Scale::linear, {}, "Balance between the dry sound and the reverb." },
    { "output", "Output", -24, 24, 0, Unit::decibels, Scale::linear, {}, "Level of the whole effect." },
    { "bypass", "Bypass", 0, 1, 0, Unit::none, Scale::linear, switchNames, "Passes the sound through unchanged." },
}};
}
