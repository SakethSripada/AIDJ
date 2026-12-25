#pragma once

#include "dsp/control/Smoother.h"
#include <array>

namespace spritz::dsp
{
/** Measures a stereo signal's level in dB for anything that reacts to it: the peak of each
    sample, a running mean of the power, or a blend of both, linked between the channels. */
class LevelDetector
{
public:
    static constexpr int maxChunk = 64;
    static constexpr float quietest = 1.0e-6f;          // -120 dB, the lowest level it reports

    void prepare (double sampleRate);
    void reset();

    /** 0 follows peaks, 1 the mean power. */
    void setRmsShare (float share)              { rmsShare.setTarget (share); }
    void setRmsSeconds (double seconds)         { rmsCoefficient = onePoleCoefficient (seconds, sampleRate); }

    /** 1 gives both channels the level of the louder one. */
    void setStereoLink (float amount)           { link.setTarget (amount); }

    /** Takes up to maxChunk finite samples. Returns true if both channels came out the same. */
    bool process (const float* const* audio, float* const* levelsDb, int numSamples);

private:
    double sampleRate = 48000, rmsCoefficient = 1;
    LinearSmoother rmsShare, link;
    std::array<double, 2> meanSquares {};
};
}
