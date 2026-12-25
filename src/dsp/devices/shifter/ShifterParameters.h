#pragma once

#include "dsp/control/Lfo.h"
#include "dsp/devices/CommonParameters.h"
#include <array>

namespace spritz::dsp::shifter
{
enum Parameter : std::size_t
{
    mode, shift, fine, followNotes, carrier, drive, lfoRate, lfoDepth,
    feedback, sync, delay, division, lowCut, highCut, mix, output, bypass, numParameters
};

enum class Mode { shift, opposite, ring };
enum class Carrier { sine, triangle, square };

inline constexpr std::string_view modeNames[] { "Shift", "Opposite", "Ring" };
inline constexpr std::string_view carrierNames[] { "Sine", "Triangle", "Square" };

inline constexpr float lowCutOff = 20, highCutOff = 20000;

inline constexpr std::array<ParameterInfo, numParameters> table
{{
    common::choice ("mode", "Mode", modeNames, 0, "Moves every tone by the same number of hertz on both sides, up on one side and down on the other, or both ways at once as a ring modulator."),
    { "shift", "Shift", -5000, 5000, 80, Unit::hertz, Scale::linear, {}, "How far tones move; a few hertz drift slowly, hundreds turn chords into bells." },
    { "fine", "Fine", -10, 10, 0, Unit::hertz, Scale::linear, {}, "Adds a little to the shift, for slow, endless movement." },
    common::toggle ("followNotes", "Follow Notes", false, "Adds the pitch of the last note the device received to the shift, so that a ring modulator plays in tune."),
    common::choice ("carrier", "Carrier", carrierNames, 0, "The tone inside the ring modulator; triangle and square add more and brighter clangs."),
    { "drive", "Drive", 0, 100, 0, Unit::percent, Scale::linear, {}, "Saturates the sound before it is shifted, which makes the result denser." },
    { "lfoRate", "LFO Rate", 0.01f, 20, 0.5f, Unit::hertz, Scale::logarithmic, {}, "How fast the shift swings around its place." },
    { "lfoDepth", "LFO Depth", 0, 500, 0, Unit::hertz, Scale::linear, {}, "How far the shift swings." },
    { "feedback", "Feedback", 0, 95, 0, Unit::percent, Scale::linear, {}, "Shifts the result again and again: rising or falling spirals, or echoes that climb." },
    common::toggle ("sync", "Sync", false, "Sets the delay of the feedback in note lengths."),
    { "delay", "Delay", 0.5f, 1000, 30, Unit::milliseconds, Scale::logarithmic, {}, "Time between one shift and the next when there is feedback." },
    { "division", "Length", 0, 23, (float) noteLengthIndex ("1/8"), Unit::none, Scale::linear, noteLengthNames, "Time between one shift and the next when sync is on." },
    { "lowCut", "Low Cut", lowCutOff, 2000, lowCutOff, Unit::hertz, Scale::logarithmic, {}, "Takes out rumble from tones that were shifted far down; off at 20 Hz." },
    { "highCut", "High Cut", 500, highCutOff, highCutOff, Unit::hertz, Scale::logarithmic, {}, "Darkens the result, more on every repeat; off at 20 kHz." },
    common::mix, common::output, common::bypass
}};
}
