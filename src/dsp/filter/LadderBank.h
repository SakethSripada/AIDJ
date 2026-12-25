#pragma once

#include "dsp/core/Simd.h"

namespace spritz::dsp::inline DAW_SIMD_NAMESPACE
{
/** Eight four-pole low-pass ladders side by side, with zero-delay feedback and a saturating
    input stage. Single precision and a fixed number of solver steps keep the lanes together,
    which makes a voice several times cheaper than with StereoLadder.

    Each stage is a trapezoidal one-pole with gain G = g / (1 + g), g = tan (pi hz / rate). The
    feedback is solved within the sample instead of being delayed by one, so the cutoff and
    the pitch of self-oscillation are exact. Oscillation starts at a feedback of 4.

    The solved equation is u = x - k (G^4 f(u) + S), where S is what the stages hold and f is
    the saturation u / sqrt (1 + u^2). */
struct LadderBank
{
    struct Coefficients
    {
        Float8 gain, feedback;
        Float8 loop, inverse;           // k G^4 and 1 / (1 + k G^4)

        void set (Float8 stageGain, Float8 k)
        {
            gain = stageGain;
            feedback = k;
            const Float8 squared = gain * gain;
            loop = k * squared * squared;
            inverse = Float8 (1.0f) / (Float8 (1.0f) + loop);
        }
    };

    /** The input to the first stage and the output of each. Weighted sums of these give the
        band-pass, high-pass and gentler low-pass responses. */
    struct Taps
    {
        Float8 input, y1, y2, y3, y4;
    };

    Float8 s1 = 0.0f, s2 = 0.0f, s3 = 0.0f, s4 = 0.0f;

    Taps process (Float8 x, const Coefficients& c)
    {
        const Float8 one (1.0f);
        const Float8 held = (one - c.gain) * mulAdd (mulAdd (mulAdd (c.gain, s1, s2), c.gain, s3), c.gain, s4);
        const Float8 target = x - c.feedback * held;

        // The solution is at least as large as both the linear one and the fully saturated
        // one. From that side the iteration converges without overshoot.
        Float8 u = copySign (max (abs (target) * c.inverse, abs (target) - c.loop), target);

        for (int i = 0; i < 2; ++i)
        {
            const Float8 r = inverseSqrt (mulAdd (u, u, one));
            const Float8 error = mulAdd (c.loop * u, r, u - target);
            u = u - error / mulAdd (c.loop * r, r * r, one);
        }

        Taps taps;
        taps.input = u * inverseSqrt (mulAdd (u, u, one));
        taps.y1 = stage (taps.input, s1, c.gain);
        taps.y2 = stage (taps.y1, s2, c.gain);
        taps.y3 = stage (taps.y2, s3, c.gain);
        taps.y4 = stage (taps.y3, s4, c.gain);
        return taps;
    }

private:
    static Float8 stage (Float8 x, Float8& s, Float8 gain)
    {
        const Float8 v = gain * (x - s);
        const Float8 y = v + s;
        s = y + v;
        return y;
    }
};
}
