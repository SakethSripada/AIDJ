#pragma once

#include <algorithm>
#include <cmath>

/** The static curve of a compressor with a soft knee, after Giannoulis, Massberg and Reiss,
    "Digital dynamic range compressor design", JAES 60(6), 2012.

    The curve is split into how far the level is over the threshold and how much of that is
    taken away. Smoothing the first and multiplying by the second lets the ratio move through
    1:1, from compression to upward expansion, without a jump. */
namespace spritz::dsp
{
/** How far a level is over the threshold in dB, rising gradually across the knee. */
inline float amountOver (float levelDb, float thresholdDb, float kneeDb)
{
    const float over = levelDb - thresholdDb, half = 0.5f * kneeDb;
    const float inside = over + half;
    const float curved = inside * inside / (2.0f * std::max (kneeDb, 1.0e-3f));
    return over >= half ? over : (inside <= 0.0f ? 0.0f : curved);
}

/** The share of the overshoot removed at a ratio: 0 at 1:1, 1 at infinity, negative below 1:1. */
inline float reductionSlope (float ratio)       { return 1.0f - 1.0f / ratio; }

/** How much faster a compressor settles when its detector listens to its own output.

    With a detector after the gain, dy/dt = (F (level - y) - y) / time, where F is chosen to
    give the same static curve. Solving for y shows a compressor with the detector before the
    gain whose rate is multiplied by 1 + F', and 1 + F' is what this returns: the ratio when
    the output is above the knee, 1 when below. Using it directly avoids the one-sample delay
    of a real loop, which is unstable at high ratios and short attacks. */
inline float feedbackRate (float outputDb, float thresholdDb, float kneeDb, float slope)
{
    const float inside = outputDb - thresholdDb + 0.5f * kneeDb;

    if (inside <= 0.0f)
        return 1.0f;

    const float aboveKnee = 1.0f - slope;
    const float squared = kneeDb > 0.0f ? 1.0f - 2.0f * slope * inside / kneeDb : 0.0f;
    return squared > aboveKnee * aboveKnee ? 1.0f / std::sqrt (squared) : 1.0f / aboveKnee;
}
}
