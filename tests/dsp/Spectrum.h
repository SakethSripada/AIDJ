#pragma once

#include "dsp/core/Kaiser.h"
#include "dsp/core/Math.h"
#include <bit>
#include <complex>
#include <span>
#include <vector>

namespace spritz::dsp::test
{
/** An in-place forward transform of a power-of-two length. Separate from the one in the
    library, so that a fault there can't hide itself, and in double precision, so that its
    own noise lies far below what is measured. */
inline void transform (std::vector<std::complex<double>>& x)
{
    const auto size = x.size();

    for (std::size_t i = 1, reversed = 0; i < size; ++i)
    {
        auto bit = size >> 1;
        for (; (reversed & bit) != 0; bit >>= 1)
            reversed ^= bit;
        reversed |= bit;

        if (i < reversed)
            std::swap (x[i], x[reversed]);
    }

    for (std::size_t length = 2; length <= size; length *= 2)
    {
        std::vector<std::complex<double>> twiddle (length / 2);
        for (std::size_t k = 0; k < length / 2; ++k)
            twiddle[k] = std::polar (1.0, -twoPi * (double) k / (double) length);

        for (std::size_t start = 0; start < size; start += length)
            for (std::size_t k = 0; k < length / 2; ++k)
            {
                const auto a = x[start + k], b = x[start + k + length / 2] * twiddle[k];
                x[start + k] = a + b;
                x[start + k + length / 2] = a - b;
            }
    }
}

/** Magnitudes in dBFS of each bin of a power-of-two block. There is no window, so test tones
    must complete a whole number of cycles; use exactBin() to pick one. */
inline std::vector<double> spectrumDb (const float* samples, std::size_t size)
{
    std::vector<std::complex<double>> x (samples, samples + size);
    transform (x);

    std::vector<double> result (size / 2);
    for (std::size_t k = 0; k < result.size(); ++k)
        result[k] = 20.0 * std::log10 (std::max (1.0e-12, std::abs (x[k]) * (k == 0 ? 1.0 : 2.0) / (double) size));

    return result;
}

/** The odd bin nearest a frequency. An odd bin's harmonics share no aliases with it. */
inline std::size_t exactBin (double hz, double sampleRate, std::size_t size)
{
    return (std::size_t) std::lround (hz * (double) size / sampleRate) | 1;
}

/** The loudest bin up to 20 kHz that isn't a harmonic, relative to the fundamental. */
inline double worstAliasDb (const std::vector<double>& spectrum, std::size_t fundamental, double sampleRate)
{
    double worst = -240;
    const auto last = std::min (spectrum.size() - 1, (std::size_t) (20000.0 * 2.0 * (double) spectrum.size() / sampleRate));

    for (std::size_t k = 1; k <= last; ++k)
        if (k % fundamental != 0)
            worst = std::max (worst, spectrum[k]);

    return worst - spectrum[fundamental];
}

/** Total power of harmonics 2 to 20, relative to the fundamental. */
inline double distortionDb (const std::vector<double>& spectrum, std::size_t fundamental)
{
    double power = 0;

    for (std::size_t h = 2; h <= 20 && h * fundamental < spectrum.size(); ++h)
        power += std::pow (10.0, spectrum[h * fundamental] / 10.0);

    return 10.0 * std::log10 (std::max (power, 1.0e-24)) - spectrum[fundamental];
}

/** Amplitudes of each bin under a Kaiser window, over the largest power of two that fits. */
inline std::vector<double> windowedSpectrum (std::span<const float> audio, double beta)
{
    const auto size = std::bit_floor (audio.size());
    std::vector<std::complex<double>> bins (size);
    double sum = 0;

    for (std::size_t i = 0; i < size; ++i)
    {
        const double window = kaiserWindow (2.0 * ((double) i + 0.5) / (double) size - 1.0, beta);
        bins[i] = window * (double) audio[i];
        sum += window;
    }

    transform (bins);
    std::vector<double> levels (size / 2);

    for (std::size_t i = 0; i < levels.size(); ++i)
        levels[i] = 2.0 * std::abs (bins[i]) / sum;

    return levels;
}

/** The spectrum of a steady tone, seen through a window whose side lobes lie below -140 dB, so
    the pitch needn't line up with the transform. */
class Spectrum
{
public:
    Spectrum (const std::vector<float>& audio, double sampleRate, std::size_t start = 0) : rate (sampleRate)
    {
        levels = windowedSpectrum (std::span (audio).subspan (start), shape);
        double sum = 0, power = 0;

        for (std::size_t i = 0; i < 4096; ++i)
        {
            const double window = kaiserWindow (((double) i + 0.5) / 2048.0 - 1.0, shape);
            sum += window;
            power += window * window;
        }

        spreadOfTone = 4096.0 * power / (sum * sum);
    }

    /** Amplitude in dB of a tone at a frequency. Adds up the tone's whole main lobe, so it
        doesn't matter where between two bins the tone falls. */
    double levelDb (double hz) const
    {
        double sum = 1.0e-24;
        const auto center = (long) std::lround (hz / binHz());

        for (long i = std::max (0L, center - lobe); i <= std::min ((long) levels.size() - 1, center + lobe); ++i)
            sum += levels[(std::size_t) i] * levels[(std::size_t) i];

        return 10.0 * std::log10 (sum / spreadOfTone);
    }

    /** The loudest thing in dB between two frequencies that isn't a harmonic of the given one. */
    double worstSpurDb (double fundamentalHz, double fromHz, double toHz) const
    {
        double peak = 1.0e-12;

        for (auto i = (std::size_t) (fromHz / binHz()); i < std::min (levels.size(), (std::size_t) (toHz / binHz())); ++i)
        {
            const double hz = (double) i * binHz();
            const double nearest = std::max (1.0, std::round (hz / fundamentalHz)) * fundamentalHz;

            if (std::abs (hz - nearest) > (double) lobe * binHz())
                peak = std::max (peak, levels[i]);
        }

        return 20.0 * std::log10 (peak);
    }

private:
    static constexpr double shape = 17;
    static constexpr long lobe = 7;

    double binHz() const        { return rate / (double) (2 * levels.size()); }

    double rate, spreadOfTone = 1;
    std::vector<double> levels;
};
}
