#pragma once

#include "dsp/core/FastMath.h"
#include <algorithm>
#include <array>

namespace spritz::dsp
{
/** Four one-pole low-passes in a feedback loop, solved without a delay in the loop, with
    saturation where the feedback meets the input. From a feedback of 4 it oscillates by
    itself, in tune, because each stage is exact at its corner.

    This is the accurate one: double precision, solved until the error is inaudible, for one
    stereo signal. LadderBank.h is for running many voices at once. */
class StereoLadder
{
public:
    /** The level the saturation levels off at: 6 dB above full scale. */
    static constexpr double headroom = 2.0;
    static constexpr double maxFeedback = 4.2;

    /** The saturated input followed by the output of each stage. Weighted sums of these
        make every other response. */
    using Taps = std::array<Double2, 5>;

    void reset()                                        { states.fill ({}); }

    static Double2 saturate (Double2 x)                 { return fastTanh (x * (1.0 / headroom)) * headroom; }

    /** g is tan (pi f / rate). */
    Taps process (Double2 x, double g, double feedback)
    {
        const double gain = g / (1.0 + g), keep = 1.0 - gain;
        const double gain2 = gain * gain, gain4 = gain2 * gain2;

        // The last stage's output is gain4 * input + stored, whatever the input turns out to be.
        const Double2 stored = (states[0] * (gain * gain2) + states[1] * gain2 + states[2] * gain + states[3]) * keep;
        const Double2 driven = x - stored * feedback;
        const double loop = feedback * gain4;
        Double2 u = driven * (1.0 / (1.0 + loop));

        Taps taps;

        // Newton's method on u + loop * saturate (u) = driven. Once a step is small, following
        // the slope of the saturation is exact to about the step squared. That takes one step
        // unless the filter is both wide open and overdriven.
        for (int i = 0; i < maxSteps; ++i)
        {
            const auto [n, d] = fastTanhFraction (u * (1.0 / headroom));
            const Double2 dd = d * d, t = n / d;
            const Double2 step = d * ((driven - u) * d - n * (loop * headroom)) / (dd + (dd - n * n) * loop);
            taps[0] = t * headroom + (Double2 (1.0) - t * t) * step;
            u = u + step;
            const Double2 size = abs (step);

            if (std::max (size.first(), size.second()) < smallStep)
                break;
        }

        for (std::size_t i = 0; i < 4; ++i)
        {
            const Double2 v = (taps[i] - states[i]) * gain;
            taps[i + 1] = v + states[i];
            states[i] = taps[i + 1] + v;
        }

        return taps;
    }

private:
    static constexpr int maxSteps = 3;
    static constexpr double smallStep = 1.0e-3;

    std::array<Double2, 4> states;
};
}
