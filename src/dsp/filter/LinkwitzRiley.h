#pragma once

#include "dsp/filter/Svf.h"

namespace spritz::dsp
{
/** Splits a signal in two with 24 dB/oct slopes. The halves add up to the input passed
    through an all-pass filter, so their sum has a flat response. */
class LinkwitzRiley
{
public:
    struct Coefficients
    {
        Svf::Coefficients lowPass, highPass;

        static Coefficients design (double hz, double sampleRate)
        {
            const double flat = std::sqrt (0.5);
            return { Svf::Coefficients::lowPass (hz, flat, sampleRate), Svf::Coefficients::highPass (hz, flat, sampleRate) };
        }
    };

    struct Bands
    {
        double low, high;
    };

    void reset()    { *this = {}; }

    Bands process (double x, const Coefficients& c)
    {
        return { lows[1].process (lows[0].process (x, c.lowPass), c.lowPass),
                 highs[1].process (highs[0].process (x, c.highPass), c.highPass) };
    }

    /** The phase shift of a split at the same frequency, for bands that didn't go through it. */
    double allPass (double x, const Coefficients& c)
    {
        const auto bands = process (x, c);
        return bands.low + bands.high;
    }

private:
    Svf lows[2], highs[2];
};
}
