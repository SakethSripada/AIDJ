#pragma once

#include "dsp/core/Double2.h"
#include "dsp/core/Math.h"
#include <algorithm>
#include <cmath>

namespace spritz::dsp
{
/** The color of a transformer. The magnetic flux in its core is the voltage added up over
    time, so low notes reach the limits of the iron long before high ones do. For a sine the
    third harmonic falls by 40 dB for each decade of frequency, and rises by 2 dB relative to
    the note for each dB of level. No curve that looks at one sample at a time can do that.

    The output is the rate of change of the saturated flux, G (flux), with
    G (f) = atan (sqrt (3k) f) / sqrt (3k) = f - k f^3 + ... The chain rule gives that without
    taking differences between samples. */
class IronCore
{
public:
    void prepare (double sampleRate)
    {
        const double tuning = pi * referenceHz / sampleRate;
        input = tuning;
        lowLeak = tuning * lowestHz / referenceHz;
        leak = tuning * leakShare;
        reset();
    }

    void reset()                                        { flux = lastInput = lows = lastOutput = {}; }

    Double2 process (Double2 x)
    {
        // The trapezoidal rule for flux' = w (x - leakShare flux).
        flux = (flux * (1.0 - leak) + (x + lastInput) * input) * Double2 (1.0 / (1.0 + leak));
        lastInput = x;

        const Double2 bend = flux * flux * (3.0 * depth);
        return x - (x - flux * leakShare) * bend / (bend + 1.0);
    }

    /** Makes up for what the core takes from low notes, given its output and how hard it is driven.
        A sine at the reference level leaves it (sqrt (1 + u^2) + 1) / 2 times quieter, where u is
        sqrt (3k) times its flux. Below the note where u is 1 that comes close to a slope of 6 dB
        for each octave, so a shelf brings back a tone of any pitch to within a decibel. */
    Double2 keepLevel (Double2 y, double drive, double referencePeak)
    {
        lows = (lows * (1.0 - lowLeak) + (y + lastOutput) * input) * Double2 (1.0 / (1.0 + lowLeak));
        lastOutput = y;
        const double shelf = 0.54 * std::sqrt (3.0 * depth) * referencePeak * drive;       // its corner, as a share of referenceHz
        return y + lows * std::max (0.0, shelf - lowestHz / referenceHz);
    }

private:
    static constexpr double referenceHz = 100;          // where flux and voltage are the same size
    static constexpr double leakShare = 5.0 / referenceHz;      // the flux forgets below 5 Hz, or an offset would build up
    static constexpr double lowestHz = 6;               // where the shelf ends
    static constexpr double depth = 0.05;

    Double2 flux, lastInput, lows, lastOutput;
    double input = 0, leak = 0, lowLeak = 0;
};
}
