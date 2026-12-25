#pragma once

#include "dsp/spectral/Fft.h"
#include <complex>
#include <cstdint>
#include <span>
#include <vector>

namespace spritz::analysis
{
/** The Fourier transform that both separators were trained on: 4096 samples under a Hann window, every
    1024 samples, at 44.1 kHz. Adding up the inverse of all frames gives back the sound. */
class FrameTransform
{
public:
    static constexpr int length = 4096, hop = 1024, numBins = length / 2 + 1;
    static constexpr int framesPerSample = length / hop;                // so many frames hear each sample
    static constexpr double sampleRate = 44100;

    FrameTransform();

    /** From `length` samples to numBins numbers, not scaled. */
    void forward (const float* samples, std::complex<float>* bins);

    /** Adds what the frame contributes to `length` samples. */
    void addInverse (const std::complex<float>* bins, float* samples);

    /** The same for the frame that begins at `start` in a longer sound, and may reach over its ends. */
    void forward (std::span<const float> sound, std::int64_t start, std::complex<float>* bins);
    void addInverse (const std::complex<float>* bins, std::span<float> sound, std::int64_t start);

private:
    dsp::Fft fft { length };
    dsp::AlignedVector window, time, spectrum, edge;
};
}
