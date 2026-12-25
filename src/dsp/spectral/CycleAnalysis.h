#pragma once

#include "dsp/spectral/Fft.h"
#include <complex>
#include <span>

namespace spritz::dsp
{
/** The harmonics of cycles that all have the same length, which may be any. A length that isn't a power of two
    is turned into a convolution of one that is (Bluestein's method), so that it takes hardly longer. */
class CycleAnalysis
{
public:
    /** Allocates. It finds the harmonics below numHarmonics, as far as the length allows. */
    CycleAnalysis (std::size_t length, std::size_t numHarmonics);

    /** Element h is the coefficient of e^(i 2 pi h phase). Element 0 stays empty. */
    std::vector<std::complex<double>> operator() (std::span<const float> cycle);

private:
    using Complex = std::complex<double>;

    std::size_t length, count;
    bool isDirect;
    Fft fft;
    AlignedVector real, imaginary, realBins, imaginaryBins, sum;
    std::vector<Complex> chirp;
    AlignedVector chirpReal, chirpImaginary, chirpNegative;     // spectra of what the turned cycle is convolved with
};
}
