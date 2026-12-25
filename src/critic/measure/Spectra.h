#pragma once

#include "dsp/spectral/Fft.h"
#include <array>
#include <functional>
#include <span>
#include <vector>

namespace spritz::critic
{
/** Third octaves from 200 Hz to 8 kHz, where instruments cover each other. */
inline constexpr int numBands = 17;

/** The energy of a sound during one moment, as mean squares of both channels together. */
struct Spectrum
{
    double loudness = 0;                        // weighted like the ear, as in BS.1770
    double low = 0;                             // 20 to 150 Hz: kick and bass
    double lowMid = 0;                          // 180 to 400 Hz: where mud is
    double high = 0;                            // above 5 kHz
    std::array<double, numBands> bands {};

    Spectrum& operator+= (const Spectrum&);
    Spectrum operator* (double) const;
};

double toLufs (double loudness);                // -100 for silence
double toDb (double energyRatio);               // -100 for nothing

/** Measures single windows of a sound. */
class SpectrumMeter
{
public:
    static constexpr int size = 4096;           // 93 ms, enough to tell a bass from what is above it
    using Channels = std::array<std::span<const float>, 2>;

    explicit SpectrumMeter (double sampleRate);

    /** Both channels have `size` frames. */
    Spectrum measure (const Channels&);

private:
    dsp::Fft fft { size };
    dsp::AlignedVector window, windowed, spectrum;
    std::vector<float> ear;                     // the weight of each bin
    std::vector<int> bandOf;                    // -1 outside of all
    double scale = 1, hertzPerBin = 1;
};
}
