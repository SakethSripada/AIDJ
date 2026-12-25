#pragma once

#include "dsp/core/Double2.h"

namespace spritz::dsp
{
/** The curve x / sqrt (1 + x²), averaged along the line between samples rather than read at
    each one, which lowers aliasing by some 20 dB at four times the sample rate.

    This is first-order antiderivative antialiasing. The antiderivative here is
    sqrt (1 + x²), and its difference quotient simplifies to a form with no small
    differences in it, so there is no special case for slow signals. Delays by half a sample. */
class SoftSaturator
{
public:
    void reset()                                        { last = {}; lastRoot = 1.0; }

    Double2 process (Double2 x)
    {
        const Double2 root = sqrt (Double2 (1.0) + x * x);
        const Double2 y = (x + last) / (root + lastRoot);
        last = x;
        lastRoot = root;
        return y;
    }

private:
    Double2 last, lastRoot { 1.0 };
};
}
