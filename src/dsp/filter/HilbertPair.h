#pragma once

#include "dsp/core/Double2.h"
#include <array>
#include <vector>

namespace spritz::dsp
{
/** Turns a signal into two copies a quarter of a cycle apart at every frequency from 20 Hz to
    20 kHz, by two chains of all-pass filters. A partial becomes a rotating pair, cos and sin,
    which can be turned faster or slower to shift its frequency by a fixed amount.

    Both copies are also delayed in phase, and unevenly, so mixing them with the input gives
    notches. */
class HilbertPair
{
public:
    /** Allocates. */
    void prepare (double sampleRate);
    void reset();

    /** The first number is the in-phase copy, the second lags it by 90 degrees. */
    Double2 process (float x)
    {
        // Each step is a (x + y[n-2]) - x[n-2], with one chain in each half.
        Double2 value (x, previous);
        previous = x;

        for (auto& s : sections)
        {
            const Double2 output = (value + s.outputs[turn]) * s.coefficients - s.inputs[turn];
            s.inputs[turn] = value;
            s.outputs[turn] = output;
            value = output;
        }

        turn = 1 - turn;
        return value;
    }

private:
    struct Section
    {
        Double2 coefficients;
        std::array<Double2, 2> inputs, outputs;             // of the last two samples, alternating
    };

    std::vector<Section> sections;
    double previous = 0;
    std::size_t turn = 0;
};

/** Moves the frequencies of a rotating pair up by the angle's speed, or down if it falls.
    Give it the cosine and sine of the angle. */
inline double rotatePair (Double2 pair, double cosine, double sine)
{
    return pair.first() * cosine - pair.second() * sine;
}
}
