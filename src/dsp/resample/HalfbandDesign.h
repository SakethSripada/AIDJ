#pragma once

#include <vector>

/** Designs for filters that halve or double a sample rate. The response is symmetrical
    about a quarter of the higher rate, so half of an FIR's taps are zero and an IIR splits
    into two chains of all-pass sections running at the lower rate.

    `passband` is the highest frequency kept, as a fraction of the higher rate, below 0.25.
    The stopband starts at 0.5 - passband. */
namespace spritz::dsp
{
/** Returns the non-zero taps of a linear-phase filter with unity gain per phase, leaving
    out the center tap, which is 1. The count K is even and the full filter has 2K - 1 taps. */
std::vector<float> designHalfbandFir (double passband, double attenuationDb);

/** Returns the all-pass coefficients of an elliptic filter in ascending order. Even-numbered
    entries form the first chain and odd-numbered ones the second. The count is even, and
    the filter falls short of the attenuation if that would take more than the given number. */
std::vector<double> designHalfbandIir (double passband, double attenuationDb, int mostSections = 12);
}
