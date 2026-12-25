#pragma once

#include "dsp/core/Math.h"
#include <span>

namespace spritz::dsp
{
/** A tuned feedback comb. The delay is shortened by what the loop's damping filter adds, so
    the lowest resonance stays on pitch. Memory belongs to the caller.

    This is the light one for voices. The filter effect's CombModel also saturates, and takes
    a new pitch on every sample. */
class Comb
{
public:
    struct Coefficients
    {
        float delay = 100;              // samples
        float feedback = 0;             // negative for the hollow, odd-harmonic comb
        float damping = 1;              // one-pole gain: 1 leaves the loop bright

        /** `feedback` is from -1 to 1. `dampingHz` is where the loop starts to dull. */
        static Coefficients design (double hz, double feedback, double dampingHz, double sampleRate, int maxDelay)
        {
            Coefficients c;
            const double g = std::tan (pi * std::min (dampingHz, sampleRate * 0.49) / sampleRate);
            c.damping = (float) (g / (1.0 + g));
            c.feedback = (float) feedback;

            const double w = std::tan (pi * std::min (hz, sampleRate * 0.45) / sampleRate) / g;
            const double lag = std::atan (w) / (twoPi * hz) * sampleRate;
            const double period = sampleRate / hz * (feedback < 0.0 ? 0.5 : 1.0);
            c.delay = (float) std::clamp (period - lag, 2.0, (double) maxDelay);
            return c;
        }
    };

    /** The memory's size must be a power of two. The longest delay is four samples less. */
    void start (std::span<float> memory)
    {
        std::fill (memory.begin(), memory.end(), 0.0f);
        line = memory;
        writeIndex = 0;
        damped = 0;
    }

    float process (float x, const Coefficients& c)
    {
        const std::size_t mask = line.size() - 1;
        const auto at = [&] (std::size_t delay) { return line[(writeIndex - delay) & mask]; };

        const auto whole = (std::size_t) c.delay;
        const float t = c.delay - (float) whole;
        const float a = at (whole - 1), b = at (whole), d = at (whole + 1), e = at (whole + 2);

        // Four-point Lagrange: its delay is truer than Hermite's near the top of the range,
        // where the loop is only a few samples long.
        const float tm = t - 1.0f, tp = t + 1.0f, tm2 = t - 2.0f;
        const float delayed = -t * tm * tm2 * a / 6.0f + tp * tm * tm2 * 0.5f * b - tp * t * tm2 * 0.5f * d + tp * t * tm * e / 6.0f;

        const float v = (delayed - damped) * c.damping;
        const float dull = v + damped;
        damped = dull + v;

        // The loop saturates gently, which bounds the sound when the feedback nears 1.
        const float y = x + c.feedback * dull;
        const float limited = y / std::sqrt (1.0f + 0.04f * y * y);
        line[writeIndex & mask] = limited;
        ++writeIndex;
        return limited;
    }

private:
    std::span<float> line;
    std::size_t writeIndex = 0;
    float damped = 0;
};
}
