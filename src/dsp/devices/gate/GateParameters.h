#pragma once

#include "dsp/devices/CommonParameters.h"
#include "dsp/dynamics/DynamicsCore.h"
#include "dsp/dynamics/SidechainFilter.h"

namespace spritz::dsp
{
struct GateParameters
{
    enum Index
    {
        mode, trigger, threshold, hysteresis, ratio, range, boost, attack, hold, release, lookahead, flip,
        sidechainListen, sidechainLowCut, sidechainHighCut,
        mix, output, bypass, count
    };

    enum Mode { gate, expander, upward };
    enum Trigger { sound, notes };

    static constexpr std::string_view modes[] { "Gate", "Expander", "Upward" };
    static constexpr std::string_view triggers[] { "Sound", "Notes" };
    static constexpr std::string_view lookaheads[] { "Off", "1 ms", "2 ms", "5 ms" };
    static constexpr double lookaheadSeconds[] { 0, 0.001, 0.002, 0.005 };

    static constexpr ParameterInfo table[]
    {
        common::choice ("mode", "Mode", modes, gate,
                        "Gate is open or shut, Expander turns quiet sounds down little by little, and Upward turns loud hits up instead."),
        common::choice ("trigger", "Opens To", triggers, sound,
                        "Sound opens the gate when it is loud enough. Notes opens it for as long as a note on the track is held, for chopped rhythms."),
        { "threshold", "Threshold", -80, 0, -40, Unit::decibels, Scale::linear, {},
          "Sounds louder than this get through." },
        { "hysteresis", "Hysteresis", 0, 24, 4, Unit::decibels, Scale::linear, {},
          "How far below the threshold the sound must fall before the gate shuts. More stops it from fluttering." },
        { "ratio", "Ratio", 1, 20, 3, Unit::ratio, Scale::logarithmic, {},
          "How strongly Expander and Upward stretch the difference between loud and quiet." },
        { "range", "Range", 0, 90, 60, Unit::decibels, Scale::linear, {},
          "How far the sound is turned down when shut. Small amounts sound more natural than silence." },
        { "boost", "Boost", 0, DynamicsCore::mostBoostDb, 4, Unit::decibels, Scale::linear, {},
          "The most that Upward adds to loud hits." },
        { "attack", "Attack", 0.02f, 50, 0.5f, Unit::milliseconds, Scale::logarithmic, {},
          "How long the gate takes to open. Longer softens the start of each hit." },
        { "hold", "Hold", 0, 500, 20, Unit::milliseconds, Scale::linear, {},
          "Stays open for this long after the sound has fallen. Below 15 ms, bass notes can make it flutter." },
        { "release", "Release", 2, 2000, 100, Unit::milliseconds, Scale::logarithmic, {},
          "How quickly the sound fades once the gate shuts." },
        common::choice ("lookahead", "Lookahead", lookaheads, 1,
                        "Delays the sound a little so that the gate is open before a hit arrives.", false),
        common::toggle ("flip", "Flip", false,
                        "Turns the sound down while the gate would be open. With a sidechain, this makes room for another track."),
        common::toggle ("sidechainListen", "Listen to Sidechain", false, "Plays what the gate reacts to."),
        { "sidechainLowCut", "Sidechain Low Cut", SidechainFilter::highPassOff, 5000, SidechainFilter::highPassOff, Unit::hertz, Scale::logarithmic, {},
          "Sound below this frequency can't open the gate. Off at the minimum." },
        { "sidechainHighCut", "Sidechain High Cut", 100, SidechainFilter::lowPassOff, SidechainFilter::lowPassOff, Unit::hertz, Scale::logarithmic, {},
          "Sound above this frequency can't open the gate. Off at the maximum." },
        common::mix,
        common::output,
        common::bypass
    };

    static_assert (std::size (table) == count);
};
}
