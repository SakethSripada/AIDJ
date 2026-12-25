#include "analysis/separation/FrameTransform.h"

#include "dsp/core/Math.h"
#include <algorithm>
#include <cmath>

namespace spritz::analysis
{
FrameTransform::FrameTransform() : window (length), time (length), spectrum (length), edge (length)
{
    for (std::size_t i = 0; i < length; ++i) window[i] = (float) (0.5 - 0.5 * std::cos (dsp::twoPi * (double) i / length));
}

void FrameTransform::forward (const float* samples, std::complex<float>* bins)
{
    for (std::size_t i = 0; i < length; ++i) time[i] = samples[i] * window[i];
    fft.forward (time.data(), spectrum.data());

    bins[0] = spectrum[0];
    bins[numBins - 1] = spectrum[1];
    for (std::size_t bin = 1; bin + 1 < numBins; ++bin) bins[bin] = { spectrum[2 * bin], spectrum[2 * bin + 1] };
}

void FrameTransform::addInverse (const std::complex<float>* bins, float* samples)
{
    spectrum[0] = bins[0].real();
    spectrum[1] = bins[numBins - 1].real();

    for (std::size_t bin = 1; bin + 1 < numBins; ++bin)
    {
        spectrum[2 * bin] = bins[bin].real();
        spectrum[2 * bin + 1] = bins[bin].imag();
    }

    fft.inverse (spectrum.data(), time.data());
    constexpr float overlapping = 1.5f;             // what four squared windows add up to
    for (std::size_t i = 0; i < length; ++i) samples[i] += time[i] * window[i] / overlapping;
}

void FrameTransform::forward (std::span<const float> sound, std::int64_t start, std::complex<float>* bins)
{
    const auto end = (std::int64_t) sound.size();
    if (start >= 0 && start + length <= end) return forward (sound.data() + start, bins);

    std::ranges::fill (edge, 0.0f);
    for (auto n = std::max<std::int64_t> (start, 0); n < std::min (start + length, end); ++n) edge[(std::size_t) (n - start)] = sound[(std::size_t) n];
    forward (edge.data(), bins);
}

void FrameTransform::addInverse (const std::complex<float>* bins, std::span<float> sound, std::int64_t start)
{
    const auto end = (std::int64_t) sound.size();
    if (start >= 0 && start + length <= end) return addInverse (bins, sound.data() + start);

    std::ranges::fill (edge, 0.0f);
    addInverse (bins, edge.data());
    for (auto n = std::max<std::int64_t> (start, 0); n < std::min (start + length, end); ++n) sound[(std::size_t) n] += edge[(std::size_t) (n - start)];
}
}
