#pragma once

#include "analysis/beats/BeatModel.h"
#include "analysis/beats/TempoPath.h"
#include "dsp/sample/SampleBuffer.h"

namespace spritz::analysis
{
/** What the search for the grid listens to. */
struct GridInput
{
    const dsp::SampleBuffer& sound;
    const OnsetCurve& onsets;
    const MelSpectrogram& bands;
    const BeatOdds* odds = nullptr;             // from the model, if there is one
    double audibleStart = 0, audibleEnd = 0;    // seconds
};

struct GridEstimate
{
    BeatGrid grid;                              // not valid if there is no pulse
    TempoPath::Kind kind = TempoPath::Kind::steady;
    float confidence = 0;                       // 0 to 1, that mixing on it will sound right
    float barConfidence = 0;                    // that bars start where it says
    double jitter = 0, clarity = 0;             // see TempoPath
};

/** A beat of the grid is where the attack of the kick on it begins, or of whatever else is played there
    when there is no kick. Beat 0 is the first downbeat that is heard: a bar of which no more than the
    first beat is missing counts, what comes before is a pickup. */
GridEstimate findGrid (const GridInput&);
}
