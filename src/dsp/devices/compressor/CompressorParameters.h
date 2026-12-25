#pragma once

#include "dsp/devices/CommonParameters.h"
#include "dsp/dynamics/SidechainFilter.h"

namespace spritz::dsp
{
struct CompressorParameters
{
    enum Index
    {
        style, threshold, ratio, knee, attack, release, autoRelease, hold, lookahead, range,
        detector, rmsTime, stereoLink, makeup, autoMakeup,
        sidechainListen, sidechainHighPass, sidechainLowPass,
        sidechainBellFrequency, sidechainBellGain, sidechainBellQ,
        mix, output, bypass, count
    };

    enum Style { clean, punch, glue, opto };

    static constexpr std::string_view styles[] { "Clean", "Punch", "Glue", "Opto" };
    static constexpr std::string_view lookaheads[] { "Off", "1 ms", "2 ms", "5 ms", "10 ms" };
    static constexpr double lookaheadSeconds[] { 0, 0.001, 0.002, 0.005, 0.01 };

    /** The top of the ratio's range stands for infinity. */
    static constexpr float infiniteRatio = 100;

    static constexpr ParameterInfo table[]
    {
        common::choice ("style", "Style", styles, clean,
                        "Clean follows the settings exactly, Punch lets more of each hit through, "
                        "Glue listens to its own output with an RMS detector, and Opto recovers more slowly the longer it works."),
        { "threshold", "Threshold", -60, 0, -18, Unit::decibels, Scale::linear, {},
          "The level above which the sound is turned down." },
        { "ratio", "Ratio", 0.2f, infiniteRatio, 4, Unit::ratio, Scale::logarithmic, {},
          "How strongly sound over the threshold is turned down. The top setting is infinite, and below 1 it is turned up instead." },
        { "knee", "Knee", 0, 36, 6, Unit::decibels, Scale::linear, {},
          "The width of the gradual transition around the threshold." },
        { "attack", "Attack", 0.02f, 250, 10, Unit::milliseconds, Scale::logarithmic, {},
          "How quickly the level is turned down. Longer lets more of each hit through." },
        { "release", "Release", 5, 3000, 100, Unit::milliseconds, Scale::logarithmic, {},
          "How quickly the level recovers." },
        common::toggle ("autoRelease", "Auto Release", false,
                        "Recovers quickly after single hits and slowly under steady compression."),
        { "hold", "Hold", 0, 50, 10, Unit::milliseconds, Scale::linear, {},
          "Waits before recovering. 10 ms keeps bass notes down to 50 Hz free of distortion." },
        common::choice ("lookahead", "Lookahead", lookaheads, 0,
                        "Delays the sound so that the compressor can react before a hit arrives.", false),
        { "range", "Range", 0, 60, 60, Unit::decibels, Scale::linear, {},
          "The most the level can be turned down." },
        { "detector", "Detector", 0, 100, 0, Unit::percent, Scale::linear, {},
          "Reacts to peaks at 0% and to average level at 100%. Used by the Clean and Opto styles." },
        { "rmsTime", "RMS Time", 1, 100, 10, Unit::milliseconds, Scale::logarithmic, {},
          "How long a stretch of sound the average level covers." },
        { "stereoLink", "Stereo Link", 0, 100, 100, Unit::percent, Scale::linear, {},
          "At 100% both sides are turned down together, which keeps the stereo image still." },
        { "makeup", "Makeup", -12, 36, 0, Unit::decibels, Scale::linear, {},
          "Raises the compressed sound to make up for lost level." },
        common::toggle ("autoMakeup", "Auto Makeup", false,
                        "Adds half the reduction that a full-scale sound would get."),
        common::toggle ("sidechainListen", "Listen to Sidechain", false, "Plays what the detector hears."),
        { "sidechainLowCut", "Sidechain Low Cut", SidechainFilter::highPassOff, 2000, SidechainFilter::highPassOff, Unit::hertz, Scale::logarithmic, {},
          "Stops sound below this frequency from triggering compression. Off at the minimum." },
        { "sidechainHighCut", "Sidechain High Cut", 200, SidechainFilter::lowPassOff, SidechainFilter::lowPassOff, Unit::hertz, Scale::logarithmic, {},
          "Stops sound above this frequency from triggering compression. Off at the maximum." },
        { "sidechainBellFreq", "Sidechain Bell Frequency", 20, 20000, 3000, Unit::hertz, Scale::logarithmic, {},
          "The center of the sidechain bell." },
        { "sidechainBellGain", "Sidechain Bell Gain", -24, 24, 0, Unit::decibels, Scale::linear, {},
          "Makes the compressor more or less sensitive around the bell's frequency." },
        { "sidechainBellQ", "Sidechain Bell Q", 0.1f, 10, 1, Unit::none, Scale::logarithmic, {},
          "How narrow the sidechain bell is." },
        common::mix,
        common::output,
        common::bypass
    };

    static_assert (std::size (table) == count);
};
}
