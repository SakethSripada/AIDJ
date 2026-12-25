#pragma once

#include "dsp/core/Math.h"
#include <cstdint>

namespace spritz::dsp
{
/** Wanders smoothly between random values in -1 to 1. The same seed always gives the
    same movement, so renders repeat exactly. */
class RandomLfo
{
public:
    void reset (std::uint32_t newSeed)
    {
        state = newSeed * 2654435761u + 1u;
        from = draw();
        to = draw();
        phase = 0.5f + 0.5f * draw();
    }

    /** Moves on by a fraction of a cycle, below 1, and returns the new value. */
    float advance (float cycles)
    {
        phase += cycles;

        if (phase >= 1.0f)
        {
            phase -= 1.0f;
            from = to;
            to = draw();
        }

        return value();
    }

    float value() const
    {
        const float shaped = phase * phase * (3.0f - 2.0f * phase);
        return from + (to - from) * shaped;
    }

private:
    float draw()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return (float) (state >> 8) * (2.0f / 16777216.0f) - 1.0f;
    }

    std::uint32_t state = 1;
    float from = 0, to = 0, phase = 0;
};
}
