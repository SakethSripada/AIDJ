#include "SelfSimilarity.h"
#include "dsp/delay/FixedSincTable.h"
#include <algorithm>
#include <bit>
#include <cmath>

namespace spritz::dsp
{
SelfSimilarity::SelfSimilarity (std::size_t windowLength, std::size_t longestLag)
    : window (windowLength), fft ((int) std::bit_ceil (std::max<std::size_t> (windowLength + longestLag, 32))),
      centered ((std::size_t) fft.size()), spectrum (centered.size()), repeats (centered.size()), similarity (longestLag), table (&FixedSincTable<16>::shared())
{
}

bool SelfSimilarity::measure (const float* audio)
{
    double energy = 0, mean = 0;

    for (std::size_t i = 0; i < window; ++i)
        mean += audio[i] / (double) window;

    // What follows the window stays silent, so that the end never meets the start.
    for (std::size_t i = 0; i < window; ++i)
    {
        centered[i] = (float) (audio[i] - mean);
        energy += (double) centered[i] * centered[i];
    }

    rms = std::sqrt (energy / (double) window);

    if (energy / (double) window < 1.0e-10)
        return false;

    // The inverse transform of the power spectrum is the audio's product with itself at every lag.
    fft.forward (centered.data(), spectrum.data());
    spectrum[0] *= spectrum[0];
    spectrum[1] *= spectrum[1];

    for (std::size_t i = 2; i < spectrum.size(); i += 2)
    {
        spectrum[i] = spectrum[i] * spectrum[i] + spectrum[i + 1] * spectrum[i + 1];
        spectrum[i + 1] = 0;
    }

    fft.inverse (spectrum.data(), repeats.data());
    double both = 2.0 * energy;

    for (std::size_t lag = 0; lag < similarity.size(); ++lag)
    {
        similarity[lag] = both > 1.0e-15 ? 2.0 * repeats[lag] / both : 0.0;
        both -= (double) centered[lag] * centered[lag] + (double) centered[window - 1 - lag] * centered[window - 1 - lag];
    }

    return true;
}

SelfSimilarity::Summit SelfSimilarity::summit (std::size_t lag) const
{
    const double a = similarity[lag - 1], b = similarity[lag], c = similarity[lag + 1], bend = a - 2.0 * b + c;
    const double offset = bend < 0.0 ? std::clamp (0.5 * (a - c) / bend, -0.5, 0.5) : 0.0;
    return { (double) lag + offset, b - 0.25 * (a - c) * offset };
}

double SelfSimilarity::between (double lag) const
{
    const auto whole = (std::size_t) lag;
    std::array<float, 16> near;

    // Lags work both ways, so what lies before zero mirrors what comes after it.
    for (std::size_t i = 0; i < near.size(); ++i)
    {
        const auto at = (std::ptrdiff_t) whole + (std::ptrdiff_t) i - 7;
        near[i] = (float) similarity[std::min ((std::size_t) std::abs (at), similarity.size() - 1)];
    }

    return table->read (near.data() + 7, lag - (double) whole);
}

SelfSimilarity::Summit SelfSimilarity::exactSummit (std::size_t lag) const
{
    constexpr double step = 0.25;
    const double center = summit (lag).lag;
    const double a = between (center - step), b = between (center), c = between (center + step), bend = a - 2.0 * b + c;
    const double offset = bend < 0.0 ? std::clamp (0.5 * (a - c) / bend, -1.0, 1.0) : 0.0;
    return { center + offset * step, b - 0.25 * (a - c) * offset };
}
}
