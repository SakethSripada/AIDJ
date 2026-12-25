#pragma once

#include "analysis/Analyzer.h"

namespace spritz::analysis
{
/** How loud the voice is over time, as energies, next to the whole sound. */
struct VoiceCurve
{
    std::vector<float> voice, everything;
    double perSecond = 44100.0 / 1024, start = 0;       // the time of the first value

    double secondsAt (double value) const               { return start + value / perSecond; }
};

VoiceCurve voiceCurveOf (const Audio& voice, const Audio& everything);

/** Where somebody sings or speaks. A breath doesn't end a phrase, a beat and a half does. */
std::vector<BeatSpan> findVocalPhrases (const VoiceCurve&, const BeatGrid&);

/** The level of the voice in each bar against its usual one, 0 where no phrase is. */
std::vector<float> vocalActivity (const VoiceCurve&, const std::vector<BeatSpan>&, const BeatGrid&, int bars);
}
