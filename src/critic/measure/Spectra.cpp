#include "critic/measure/Spectra.h"
#include "dsp/core/Math.h"

namespace spritz::critic
{
namespace
{
/** The power response of the K-weighting of BS.1770, from the analog filters behind it. */
double earWeight (double hz)
{
    const double shelfHz = 1681.974450955533, q = 0.7071752369554196, highPassHz = 38.13547087602444, q2 = 0.5003270373238773;
    const double top = std::pow (10.0, 3.999843853973347 / 20), middle = std::pow (top, 0.4996667741545416);

    const auto power = [] (double real, double imaginary) { return real * real + imaginary * imaginary; };
    const double x = hz / shelfHz, y = hz / highPassHz;
    const double shelf = power (1 - top * x * x, middle * x / q) / power (1 - x * x, x / q);
    return shelf * y * y * y * y / power (1 - y * y, y / q2);
}
}

Spectrum& Spectrum::operator+= (const Spectrum& o)
{
    loudness += o.loudness;
    low += o.low;
    lowMid += o.lowMid;
    high += o.high;
    for (std::size_t i = 0; i < bands.size(); ++i) bands[i] += o.bands[i];
    return *this;
}

Spectrum Spectrum::operator* (double gain) const
{
    auto result = *this;
    result.loudness *= gain;
    result.low *= gain;
    result.lowMid *= gain;
    result.high *= gain;
    for (auto& b : result.bands) b *= gain;
    return result;
}

double toLufs (double loudness)                 { return loudness > 0 ? std::max (-100.0, 10 * std::log10 (loudness) - 0.691) : -100.0; }
double toDb (double ratio)                      { return ratio > 0 ? std::max (-100.0, 10 * std::log10 (ratio)) : -100.0; }

SpectrumMeter::SpectrumMeter (double sampleRate)
    : window ((std::size_t) size), windowed ((std::size_t) size), spectrum ((std::size_t) size), hertzPerBin (sampleRate / size)
{
    double sum = 0;
    for (int i = 0; i < size; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (dsp::twoPi * (i + 0.5) / size);
        window[(std::size_t) i] = (float) w;
        sum += w * w;
    }
    scale = 2 / (sum * size);

    for (int bin = 0; bin < size / 2; ++bin)
    {
        const double hz = bin * hertzPerBin;
        const int band = hz > 0 ? (int) std::lround (3 * std::log2 (hz / 200)) : -1;
        ear.push_back (bin == 0 ? 0.0f : (float) earWeight (hz));
        bandOf.push_back (band >= 0 && band < numBands ? band : -1);
    }
}

Spectrum SpectrumMeter::measure (const Channels& sound)
{
    Spectrum result;
    const auto binAt = [this] (double hz) { return (std::size_t) std::lround (hz / hertzPerBin); };
    const auto lowFrom = binAt (20), lowTo = binAt (150), mudFrom = binAt (180), mudTo = binAt (400), highFrom = binAt (5000);

    for (const auto& channel : sound)
    {
        for (std::size_t i = 0; i < (std::size_t) size; ++i) windowed[i] = channel[i] * window[i];
        fft.forward (windowed.data(), spectrum.data());

        double loudness = 0, low = 0, lowMid = 0, high = 0;
        for (std::size_t bin = 1; bin < (std::size_t) size / 2; ++bin)
        {
            const double power = (double) spectrum[2 * bin] * spectrum[2 * bin] + (double) spectrum[2 * bin + 1] * spectrum[2 * bin + 1];
            loudness += power * ear[bin];
            if (bandOf[bin] >= 0) result.bands[(std::size_t) bandOf[bin]] += power * scale;
            if (bin >= lowFrom && bin <= lowTo) low += power;
            if (bin >= mudFrom && bin <= mudTo) lowMid += power;
            if (bin >= highFrom) high += power;
        }

        result.loudness += loudness * scale;
        result.low += low * scale;
        result.lowMid += lowMid * scale;
        result.high += high * scale;
    }

    return result;
}
}
