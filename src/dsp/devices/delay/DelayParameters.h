#pragma once

#include "dsp/Processor.h"
#include "dsp/control/TempoSync.h"
#include <array>

namespace spritz::dsp::delay
{
enum Parameter : std::size_t
{
    sync, leftTime, rightTime, leftNote, rightNote, offset, changeMode, glide,
    mode, feedback, freeze, lowCut, highCut, resonance, drive, diffusion,
    modulationRate, modulationDepth, width, duck, duckRelease, mix, output, bypass,
    numParameters
};

enum class Mode { stereo, pingPong, midSide };

inline constexpr std::string_view switchNames[] { "Off", "On" };
inline constexpr std::string_view modeNames[] { "Stereo", "Ping-pong", "Mid/side" };
inline constexpr std::string_view changeNames[] { "Repitch", "Clean" };

inline constexpr float lowCutOff = 20, highCutOff = 20000;

inline constexpr std::array<ParameterInfo, numParameters> table
{{
    { "sync", "Sync", 0, 1, 1, Unit::none, Scale::linear, switchNames, "Sets the echo times in note lengths instead of milliseconds." },
    { "leftTime", "Left Time", 1, 5000, 350, Unit::milliseconds, Scale::logarithmic, {}, "Time between left echoes when sync is off." },
    { "rightTime", "Right Time", 1, 5000, 350, Unit::milliseconds, Scale::logarithmic, {}, "Time between right echoes when sync is off." },
    { "leftNote", "Left Note", 0, 23, (float) noteLengthIndex ("1/8D"), Unit::none, Scale::linear, noteLengthNames, "Time between left echoes when sync is on." },
    { "rightNote", "Right Note", 0, 23, (float) noteLengthIndex ("1/4"), Unit::none, Scale::linear, noteLengthNames, "Time between right echoes when sync is on." },
    { "offset", "Offset", -33, 33, 0, Unit::percent, Scale::linear, {}, "Pushes the echoes ahead of the beat or drags them behind it." },
    { "changeMode", "Time Change", 0, 1, 1, Unit::none, Scale::linear, changeNames, "Whether changing the time bends the pitch like tape or fades to the new time." },
    { "glide", "Glide", 30, 500, 150, Unit::milliseconds, Scale::logarithmic, {}, "How long the pitch bend lasts when the time changes in Repitch." },
    { "mode", "Mode", 0, 2, 0, Unit::none, Scale::linear, modeNames, "Echoes each side separately, bounces between sides, or echoes the middle and sides separately." },
    { "feedback", "Feedback", 0, 120, 35, Unit::percent, Scale::linear, {}, "How much of each echo repeats; above 100 the echoes build up and saturate." },
    { "freeze", "Freeze", 0, 1, 0, Unit::none, Scale::linear, switchNames, "Repeats what is in the delay for ever and ignores new sound." },
    { "lowCut", "Low Cut", lowCutOff, 2000, 120, Unit::hertz, Scale::logarithmic, {}, "Thins out the echoes a little more on every repeat; off at 20 Hz." },
    { "highCut", "High Cut", 500, highCutOff, 8000, Unit::hertz, Scale::logarithmic, {}, "Darkens the echoes a little more on every repeat; off at 20 kHz." },
    { "resonance", "Resonance", 0, 100, 0, Unit::percent, Scale::linear, {}, "Emphasizes the echoes around the low and high cut." },
    { "drive", "Drive", 0, 100, 0, Unit::percent, Scale::linear, {}, "Saturates the echoes so that repeats get warmer and denser." },
    { "diffusion", "Diffusion", 0, 100, 0, Unit::percent, Scale::linear, {}, "Smears the echoes until they blur into a wash." },
    { "modulationRate", "Mod Rate", 0.01f, 10, 0.5f, Unit::hertz, Scale::logarithmic, {}, "Speed of the pitch wobble on the echoes." },
    { "modulationDepth", "Mod Depth", 0, 100, 0, Unit::percent, Scale::linear, {}, "Amount of pitch wobble on the echoes." },
    { "width", "Width", 0, 200, 100, Unit::percent, Scale::linear, {}, "Narrows the echoes to mono or spreads them wider." },
    { "duck", "Duck", 0, 30, 0, Unit::decibels, Scale::linear, {}, "Turns the echoes down while the dry sound plays." },
    { "duckRelease", "Duck Release", 20, 1000, 200, Unit::milliseconds, Scale::logarithmic, {}, "How quickly the echoes come back up after the dry sound stops." },
    { "mix", "Mix", 0, 100, 25, Unit::percent, Scale::linear, {}, "Balance between the dry sound and the echoes." },
    { "output", "Output", -24, 24, 0, Unit::decibels, Scale::linear, {}, "Level of the whole effect." },
    { "bypass", "Bypass", 0, 1, 0, Unit::none, Scale::linear, switchNames, "Passes the sound through unchanged." },
}};
}
