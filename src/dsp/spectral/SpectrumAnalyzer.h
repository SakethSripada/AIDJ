#pragma once

#include "dsp/core/AudioTap.h"
#include "dsp/spectral/Fft.h"
#include <array>
#include <span>

namespace spritz::dsp
{
/** Turns stereo audio into a smoothed spectrum for display, in twelfths of an octave.

    A long transform resolves the bass and a short one keeps up with hi-hats. Runs on the
    display thread, fed from an AudioTap. */
class SpectrumAnalyzer
{
public:
    static constexpr int numBins = 120;                     // ten octaves from 20 Hz

    static float frequencyOf (int bin);

    /** Allocates. A tilt of 4.5 dB per octave makes typical mixes look level; it turns about 1 kHz. */
    void prepare (double sampleRate, float tiltPerOctave = 4.5f);
    void reset();

    void push (std::span<const AudioTap::Frame>);

    /** In dB, where a full-scale sine reads 0 at 1 kHz. */
    std::span<const float> levels() const                   { return smoothed; }

private:
    /** Overlapped transforms of one length, covering part of the display. */
    struct Resolution
    {
        std::unique_ptr<Fft> fft;
        int size = 0, hop = 0, position = 0, untilNext = 0;
        int firstBin = 0, lastBin = 0;
        float attack = 1, release = 1;
        std::array<AlignedVector, 2> history;
        AlignedVector window, windowed, spectrum;
        std::vector<float> power;
    };

    double rate = 48000;
    std::array<Resolution, 2> resolutions;
    std::array<float, numBins> smoothed {}, tilt {};

    void analyze (Resolution&);
};
}
