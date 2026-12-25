#pragma once

#include "dsp/dynamics/SlidingMax.h"
#include "dsp/dynamics/TruePeak.h"
#include <vector>

namespace spritz::dsp
{
/** A lookahead limiter for one channel pair.

    For each sample it finds the gain that keeps the waveform around it under the ceiling,
    takes the minimum of that over the lookahead and hold, applies the release, and averages
    the result over the lookahead with two box filters. Every output gain is therefore a
    mean of values that are all low enough for its sample, so no peak can get past however
    fast it arrives, and the gain itself moves smoothly. */
class PeakLimiter
{
public:
    /** How far below the ceiling the peaks are held in true-peak mode, to cover what the
        detector can miss between the points it interpolates. */
    static constexpr float truePeakMarginDb = 0.1f;

    struct Settings
    {
        double releaseSeconds = 0.1;
        bool isReleaseAutomatic = true;     // fast after single peaks, slower under steady limiting
        bool isTruePeak = true;
    };

    /** Allocates. */
    void prepare (double sampleRate, double lookaheadSeconds);
    void reset();
    void setSettings (const Settings&);

    /** ceiling and link have one value per sample. The ceiling is a gain, and at a link of 1
        both channels are turned down together. Returns the smallest gain applied. */
    float process (float* left, float* right, int numSamples, const float* ceiling, const float* link);

    int latencySamples() const          { return latency; }

private:
    struct Channel
    {
        TruePeakDetector detector;
        float previousPeak = 0;
        SlidingMax<double> reduction;               // of 1 - gain
        double fast = 0, slow = 0;                  // release followers
        std::vector<std::int64_t> firstBox, secondBox;
        std::int64_t firstSum = 0, secondSum = 0;
        std::vector<float> delay;
    };

    double reductionFor (Channel&, float x, float ceiling);
    float smoothedGain (Channel&, double reduction);

    std::array<Channel, 2> channels;
    Settings settings;
    double sampleRate = 48000, release = 1, slowRelease = 1, slowCharge = 1, scale = 1;
    int window = 1, latency = 0;
    std::size_t firstPosition = 0, secondPosition = 0, delayPosition = 0;
};
}
