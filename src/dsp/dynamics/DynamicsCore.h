#pragma once

#include "dsp/dynamics/Ballistics.h"
#include "dsp/dynamics/LevelDetector.h"
#include "dsp/dynamics/SlidingMax.h"

namespace spritz::dsp
{
/** Turns a stereo signal's level into the gain change that a compressor, expander or gate calls
    for. It works in decibels and has two independent halves: what happens above one threshold
    and what happens below another. Use one for each band of a multiband effect. */
class DynamicsCore
{
public:
    static constexpr int maxChunk = LevelDetector::maxChunk;

    /** The static curve on one side of a threshold. The slope is how many dB are taken away for
        each dB beyond it, and negative slopes add gain instead. */
    struct Curve
    {
        float thresholdDb = 0, slope = 0, kneeDb = 0;
        float rangeDb = 0;                              // the most it changes the gain

        /** Above the threshold: reductionSlope() of the ratio. */
        static float downwardExpansion (float ratio)    { return ratio - 1.0f; }            // below the threshold
        static float upwardCompression (float ratio)    { return 1.0f / ratio - 1.0f; }     // below the threshold
    };

    /** Attack is the reaction to a louder sound and release to a quieter one, on both halves.
        The shape and the three switches only count above the threshold. */
    struct Timing
    {
        double attackSeconds = 0.01, releaseSeconds = 0.1;
        Ballistics::Attack shape = Ballistics::Attack::exponential;
        bool isReleaseAutomatic = false;
        bool doesReleaseGrow = false;
        bool isFeedback = false;                        // reacts as if the detector heard the output
    };

    struct Settings
    {
        Curve above, below;                             // a range of 0 switches a half off
        Timing timing;
        double holdSeconds = 0;                         // before the release begins
        float rmsShare = 0;                             // see LevelDetector
        double rmsSeconds = 0.01;
        float stereoLink = 1;
    };

    static constexpr double longestHold = 0.5;
    static constexpr float mostBoostDb = 24.0f;         // a limit on expanding above the threshold

    /** Allocates. With lookahead, delay the audio by the same number of samples. */
    void prepare (double sampleRate, int lookaheadSamples);

    /** Forgets the audio and moves to the current settings at once. */
    void reset();

    /** Curves and shares glide to their new values, times change at once. */
    void setSettings (const Settings&);

    /** Writes how many dB to take away from each channel, negative to add. Takes up to maxChunk
        finite samples. Returns the largest reduction of the chunk, at least 0. */
    float process (const float* const* detected, float* const* reductionDb, int numSamples);

private:
    using Ramp = std::array<float, maxChunk>;

    struct Channel
    {
        SlidingMax<float> hold, lowHold;
        Ballistics ballistics, lowBallistics;

        void copyGainState (const Channel& other)       // doesn't allocate, as the queues are the same size
        {
            hold = other.hold;
            lowHold = other.lowHold;
            ballistics = other.ballistics;
            lowBallistics = other.lowBallistics;
        }

        bool hasConvergedWith (const Channel& other) const
        {
            return ballistics.hasConvergedWith (other.ballistics) && lowBallistics.hasConvergedWith (other.lowBallistics);
        }
    };

    struct CurveSmoother
    {
        LinearSmoother threshold, slope, knee, range;

        std::array<LinearSmoother*, 4> all()            { return { &threshold, &slope, &knee, &range }; }
        void setTarget (const Curve&);
        bool isOn() const                               { return range.isMoving() || range.targetValue() > 0.0f; }
    };

    struct CurveRamps
    {
        alignas (16) Ramp threshold, slope, knee, range;

        void fill (CurveSmoother&, int numSamples);
    };

    void processAbove (Channel&, const CurveRamps&, const float* levels, float* reductionDb, int numSamples);
    void processBelow (Channel&, const CurveRamps&, const float* levels, float* reductionDb, int numSamples);

    double sampleRate = 48000;
    int lookahead = 0, holdWindow = 1;
    bool isFeedback = false, wasBelowOn = false;
    LevelDetector detector;
    CurveSmoother above, below;
    Ballistics::Settings ballistics, lowBallistics;
    std::array<Channel, 2> channels;
    bool isSharingGain = true;                          // the second channel's state is unused and stale
};
}
