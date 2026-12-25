#include "DynamicsCore.h"
#include "dsp/dynamics/GainComputer.h"

namespace spritz::dsp
{
namespace
{
constexpr float steepestFeedbackSlope = 0.95f;      // 20:1, where a feedback detector stops getting faster

// Raising quiet sounds stops short of raising the noise between them.
constexpr float noiseDb = -75.0f, soundDb = -60.0f;
}

void DynamicsCore::CurveSmoother::setTarget (const Curve& curve)
{
    threshold.setTarget (curve.thresholdDb);
    slope.setTarget (curve.slope);
    knee.setTarget (curve.kneeDb);
    range.setTarget (curve.rangeDb);
}

void DynamicsCore::CurveRamps::fill (CurveSmoother& smoother, int numSamples)
{
    smoother.threshold.fill (threshold.data(), numSamples);
    smoother.slope.fill (slope.data(), numSamples);
    smoother.knee.fill (knee.data(), numSamples);
    smoother.range.fill (range.data(), numSamples);
}

void DynamicsCore::prepare (double newRate, int lookaheadSamples)
{
    sampleRate = newRate;
    lookahead = lookaheadSamples;
    detector.prepare (sampleRate);
    ballistics.prepare (sampleRate);
    lowBallistics.prepare (sampleRate);

    for (auto* side : { &above, &below })
        for (auto* s : side->all())
            s->prepare (sampleRate, 0.02);

    for (auto& c : channels)
        for (auto* hold : { &c.hold, &c.lowHold })
            hold->prepare ((int) std::ceil (longestHold * sampleRate) + lookahead + 1);

    reset();
}

void DynamicsCore::reset()
{
    detector.reset();

    for (auto* side : { &above, &below })
        for (auto* s : side->all())
            s->snap (s->targetValue());

    for (auto& c : channels)
    {
        c.hold.reset();
        c.lowHold.reset();
        c.ballistics.reset();
        c.lowBallistics.reset();
    }

    isSharingGain = true;
    wasBelowOn = false;
}

void DynamicsCore::setSettings (const Settings& s)
{
    above.setTarget (s.above);
    below.setTarget (s.below);
    detector.setRmsShare (s.rmsShare);
    detector.setRmsSeconds (s.rmsSeconds);
    detector.setStereoLink (s.stereoLink);

    ballistics.shape = s.timing.shape;
    ballistics.doesReleaseGrow = s.timing.doesReleaseGrow;
    ballistics.isReleaseAutomatic = s.timing.isReleaseAutomatic;
    ballistics.setAttack (s.timing.attackSeconds, sampleRate);
    ballistics.setRelease (s.timing.isReleaseAutomatic ? Ballistics::Settings::automaticFastRelease : s.timing.releaseSeconds, sampleRate);
    isFeedback = s.timing.isFeedback;

    // The lower half follows how far a sound has fallen, which grows when it gets quieter.
    lowBallistics.setAttack (s.timing.releaseSeconds, sampleRate);
    lowBallistics.setRelease (s.timing.attackSeconds, sampleRate);

    // The reduction must also last through the lookahead, or it would let go before the sound does.
    holdWindow = 1 + (int) std::lround (std::min (s.holdSeconds, longestHold) * sampleRate) + lookahead;
}

float DynamicsCore::process (const float* const* detected, float* const* reductionDb, int numSamples)
{
    alignas (16) std::array<Ramp, 2> levels;
    float* levelChannels[] { levels[0].data(), levels[1].data() };
    const bool isLinked = detector.process (detected, levelChannels, numSamples);

    // Linked channels get the same gain, so once their states agree it's worked out only once.
    if (! isLinked && isSharingGain)
        channels[1].copyGainState (channels[0]);

    isSharingGain = isLinked && (isSharingGain || channels[0].hasConvergedWith (channels[1]));

    const bool isBelowOn = below.isOn();

    if (isBelowOn && ! wasBelowOn)
        for (auto& c : channels)
            c.lowBallistics.reset();

    wasBelowOn = isBelowOn;
    CurveRamps aboveRamps, belowRamps;
    aboveRamps.fill (above, numSamples);

    if (isBelowOn)
        belowRamps.fill (below, numSamples);

    for (std::size_t c = 0; c < (isSharingGain ? 1 : channels.size()); ++c)
    {
        processAbove (channels[c], aboveRamps, levelChannels[c], reductionDb[c], numSamples);

        if (isBelowOn)
            processBelow (channels[c], belowRamps, levelChannels[c], reductionDb[c], numSamples);
    }

    if (isSharingGain)
        std::copy_n (reductionDb[0], numSamples, reductionDb[1]);

    float most = 0;

    for (int n = 0; n < numSamples; ++n)
        most = std::max (most, std::max (reductionDb[0][n], reductionDb[1][n]));

    return most;
}

void DynamicsCore::processAbove (Channel& channel, const CurveRamps& curve, const float* levels, float* reductionDb, int numSamples)
{
    alignas (16) Ramp over;

    for (std::size_t n = 0; n < (std::size_t) numSamples; ++n)
    {
        // Limiting how far over the level counts, rather than the reduction, leaves the
        // sign of the slope out of the smoothing that follows.
        const float most = curve.slope[n] < 0.0f ? std::min (curve.range[n], mostBoostDb) : curve.range[n];
        const float limit = most / std::max (std::abs (curve.slope[n]), 1.0e-4f);
        over[n] = std::min (limit, amountOver (levels[n], curve.threshold[n], curve.knee[n]));
    }

    for (std::size_t n = 0; n < (std::size_t) numSamples; ++n)
    {
        const double target = channel.hold.push (over[n], holdWindow);
        const float slope = curve.slope[n];
        double attackRate = 1, releaseRate = 1;

        if (isFeedback && slope > 0.0f)
        {
            const float s = std::min (slope, steepestFeedbackSlope);
            const float outputDb = levels[n] - slope * (float) channel.ballistics.current();
            releaseRate = feedbackRate (outputDb, curve.threshold[n], curve.knee[n], s);

            // Relative to the rate above the knee, so that the attack setting means the same in every style.
            attackRate = releaseRate * (1.0f - s);
        }

        // A slope that gets steeper meets a distance that was limited for the one before.
        const float reduction = slope * (float) channel.ballistics.next (target, ballistics, attackRate, releaseRate);
        reductionDb[n] = std::max (reduction, -mostBoostDb);
    }
}

void DynamicsCore::processBelow (Channel& channel, const CurveRamps& curve, const float* levels, float* reductionDb, int numSamples)
{
    for (std::size_t n = 0; n < (std::size_t) numSamples; ++n)
    {
        // Holding the level rather than the distance keeps a gate open between the peaks of a low note.
        const float level = channel.lowHold.push (levels[n], holdWindow), slope = curve.slope[n];
        float under = std::min (curve.range[n] / std::max (std::abs (slope), 1.0e-4f),
                                amountOver (-level, -curve.threshold[n], curve.knee[n]));

        if (slope < 0.0f)
            under *= std::clamp ((level - noiseDb) / (soundDb - noiseDb), 0.0f, 1.0f);

        reductionDb[n] += std::clamp (slope * (float) channel.lowBallistics.next (under, lowBallistics), -curve.range[n], curve.range[n]);
    }
}
}
