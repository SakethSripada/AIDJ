#pragma once

#include "dsp/core/Kaiser.h"
#include <algorithm>
#include <vector>

namespace spritz::dsp::test
{
/** The highest magnitude of the waveform at 16 points per sample, from 128-tap filters. It is
    independent of the limiter's own detector and finer. Ignores the first 128 samples. */
inline double truePeakDb (const std::vector<float>& x)
{
    constexpr int phases = 16, length = 128;
    static const auto taps = []
    {
        std::vector<double> t ((std::size_t) (phases * length));

        for (int p = 0; p < phases; ++p)
        {
            double sum = 0;
            for (int i = 0; i < length; ++i)
            {
                const double d = i - (length / 2 - 1) - (double) p / phases;
                const double value = (std::abs (d) < 1e-12 ? 1.0 : std::sin (pi * d) / (pi * d)) * kaiserWindow (d / (length / 2), 10.0);
                t[(std::size_t) (p * length + i)] = value;
                sum += value;
            }
            for (int i = 0; i < length; ++i)
                t[(std::size_t) (p * length + i)] /= sum;
        }
        return t;
    }();

    double samplePeak = 0;
    for (float s : x)
        samplePeak = std::max (samplePeak, (double) std::abs (s));

    double peak = samplePeak;

    for (std::size_t n = length; n + length < x.size(); ++n)
    {
        // Overshoots stand next to samples that are themselves fairly high.
        if (std::max (std::abs (x[n + length / 2 - 1]), std::abs (x[n + length / 2])) < 0.5 * samplePeak)
            continue;

        for (int p = 1; p < phases; ++p)
        {
            double sum = 0;
            for (int i = 0; i < length; ++i)
                sum += taps[(std::size_t) (p * length + i)] * x[n + (std::size_t) i];
            peak = std::max (peak, std::abs (sum));
        }
    }

    return 20.0 * std::log10 (std::max (peak, 1.0e-10));
}
}
