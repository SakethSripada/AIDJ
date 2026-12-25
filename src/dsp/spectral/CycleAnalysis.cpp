#include "CycleAnalysis.h"
#include "dsp/core/Math.h"
#include <algorithm>
#include <bit>

namespace spritz::dsp
{
namespace
{
constexpr std::size_t shortestFft = 32;

bool suitsFft (std::size_t length)      { return std::has_single_bit (length) && length >= shortestFft; }
}

CycleAnalysis::CycleAnalysis (std::size_t cycleLength, std::size_t numHarmonics)
    : length (std::max<std::size_t> (cycleLength, 2)), count (std::min (numHarmonics, (length - 1) / 2 + 1)), isDirect (suitsFft (length)),
      fft ((int) (isDirect ? length : std::max (shortestFft, std::bit_ceil (length + count))))
{
    const auto size = (std::size_t) fft.size();
    for (auto* v : { &real, &realBins }) v->resize (size);
    if (isDirect) return;

    for (auto* v : { &imaginary, &imaginaryBins, &sum, &chirpReal, &chirpImaginary, &chirpNegative }) v->resize (size);
    chirp.resize (length);

    // The square is taken modulo a full turn, because it would soon be too large to be exact.
    for (std::size_t n = 0; n < length; ++n)
        chirp[n] = std::polar (1.0, -pi * (double) ((std::uint64_t) n * n % (2 * length)) / (double) length);

    // Forward as far as there are harmonics, and backward as far as there are samples.
    const auto put = [&] (std::size_t place, std::size_t n)
    {
        real[place] = (float) chirp[n].real();
        imaginary[place] = (float) -chirp[n].imag();
    };

    for (std::size_t n = 0; n < count; ++n) put (n, n);
    for (std::size_t n = 1; n < length; ++n) put (size - n, n);

    fft.forwardUnordered (real.data(), chirpReal.data());
    fft.forwardUnordered (imaginary.data(), chirpImaginary.data());
    for (auto& x : imaginary) x = -x;
    fft.forwardUnordered (imaginary.data(), chirpNegative.data());
}

std::vector<std::complex<double>> CycleAnalysis::operator() (std::span<const float> cycle)
{
    std::vector<Complex> result (count);

    if (isDirect)
    {
        std::copy_n (cycle.begin(), length, real.begin());
        fft.forward (real.data(), realBins.data());
        for (std::size_t h = 1; h < count; ++h) result[h] = Complex (realBins[2 * h], realBins[2 * h + 1]) / (double) length;
        return result;
    }

    for (auto* v : { &real, &imaginary }) std::fill (v->begin(), v->end(), 0.0f);

    for (std::size_t n = 0; n < length; ++n)
    {
        real[n] = (float) (chirp[n].real() * (double) cycle[n]);
        imaginary[n] = (float) (chirp[n].imag() * (double) cycle[n]);
    }

    fft.forwardUnordered (real.data(), realBins.data());
    fft.forwardUnordered (imaginary.data(), imaginaryBins.data());

    const auto convolved = [&] (const AlignedVector& withReal, const AlignedVector& withImaginary, AlignedVector& output)
    {
        std::fill (sum.begin(), sum.end(), 0.0f);
        fft.multiplyAdd (realBins.data(), withReal.data(), sum.data());
        fft.multiplyAdd (imaginaryBins.data(), withImaginary.data(), sum.data());
        fft.inverseUnordered (sum.data(), output.data());
    };

    convolved (chirpReal, chirpNegative, real);
    convolved (chirpImaginary, chirpReal, imaginary);

    for (std::size_t h = 1; h < count; ++h)
        result[h] = chirp[h] * Complex (real[h], imaginary[h]) / (double) length;

    return result;
}
}
