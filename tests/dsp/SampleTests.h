#pragma once

#include "DeviceTests.h"
#include "Spectrum.h"
#include "dsp/sample/SampleBuffer.h"
#include <complex>

/** Helpers for testing devices that play samples or make tones. */
namespace spritz::dsp::test
{
template <typename Function>
std::shared_ptr<const SampleBuffer> makeSample (double sampleRate, std::size_t numFrames, Function&& valueAt)
{
    std::vector<float> left (numFrames);

    for (std::size_t i = 0; i < numFrames; ++i)
        left[i] = (float) valueAt ((double) i / sampleRate);

    return SampleBuffer::create (left, {}, sampleRate);
}

inline std::shared_ptr<const SampleBuffer> makeSineSample (double hz, double sampleRate, double seconds, double amplitude = 0.5)
{
    return makeSample (sampleRate, (std::size_t) (sampleRate * seconds), [=] (double t) { return amplitude * std::sin (twoPi * hz * t); });
}

/** The loudest component below 20 kHz that isn't near one of the given frequencies, relative
    to the loudest one overall. */
inline double worstSpurDb (std::span<const float> x, double sampleRate, std::span<const double> expected)
{
    const auto bins = windowedSpectrum (x, 18.0);
    const double binWidth = sampleRate / (2.0 * (double) bins.size());
    double spur = 0, peak = 0;

    for (std::size_t i = 0; i < bins.size() && (double) i * binWidth < 20000.0; ++i)
    {
        peak = std::max (peak, bins[i]);
        const auto isNear = [&] (double hz) { return std::abs ((double) i * binWidth - hz) < 16.0 * binWidth; };

        if (std::none_of (expected.begin(), expected.end(), isNear))
            spur = std::max (spur, bins[i]);
    }

    return 20.0 * std::log10 (spur / peak + 1.0e-12);
}

/** Frequency of a steady tone, from how far its phase advances between two windows. */
inline double measureHz (std::span<const float> x, double sampleRate, double roughHz)
{
    const auto window = x.size() / 2, hop = x.size() / 2;

    const auto phaseAt = [&] (std::size_t start, double hz)
    {
        std::complex<double> sum = 0;

        for (std::size_t i = 0; i < window; ++i)
            sum += (double) x[start + i] * kaiserWindow (2.0 * ((double) i + 0.5) / (double) window - 1.0, 12.0)
                     * std::polar (1.0, -twoPi * hz * (double) (start + i) / sampleRate);

        return std::arg (sum);
    };

    double hz = roughHz;

    for (int round = 0; round < 3; ++round)
        hz += std::remainder (phaseAt (hop, hz) - phaseAt (0, hz), twoPi) / twoPi * sampleRate / (double) hop;

    return hz;
}

inline double centsBetween (double hz, double reference)    { return 1200.0 * std::log2 (hz / reference); }

/** The largest bend in the waveform, which a click raises far above that of the music. */
inline float roughness (std::span<const float> x)
{
    float worst = 0;

    for (std::size_t n = 2; n < x.size(); ++n)
        worst = std::max (worst, std::abs (x[n] - 2 * x[n - 1] + x[n - 2]));

    return worst;
}
}
