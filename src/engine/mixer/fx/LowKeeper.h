#pragma once

#include "dsp/core/Double2.h"
#include "dsp/core/Math.h"
#include <array>

namespace spritz::engine::mix
{
/** Holds the bass back from an effect that would hollow it out. What it takes and what it leaves add
    up to the input exactly, because one is made by subtracting the other. */
class LowKeeper
{
public:
    void prepare (double sampleRate, double hz)
    {
        const double g = std::tan (dsp::pi * hz / sampleRate);
        share = g / (1.0 + g);
        reset();
    }

    void reset()                                { states = {}; }

    /** Returns what is above the split. */
    dsp::Double2 highs (dsp::Double2 x)
    {
        for (auto& state : states)
        {
            const dsp::Double2 change = (x - state) * share, low = state + change;
            state = low + change;
            x = x - low;
        }

        return x;
    }

private:
    std::array<dsp::Double2, 2> states {};
    double share = 0;
};
}
