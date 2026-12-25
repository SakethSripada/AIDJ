#pragma once

#include "dsp/spectral/Fft.h"
#include <array>

namespace spritz::dsp
{
/** How the energy of stereo audio spreads over third octaves and over time. For measuring
    finished audio, as it keeps every frame and allocates. */
class BandLevels
{
public:
    static constexpr int numBands = 30;                 // ten octaves from 20 Hz
    using Frame = std::array<float, numBands>;          // mean square of both channels together

    static float lowestOf (int band);
    static float highestOf (int band)                   { return lowestOf (band + 1); }

    void prepare (double sampleRate);
    void process (const float* left, const float* right, int numSamples);

    /** Measures what is left at the end. */
    void finish();

    const std::vector<Frame>& frames() const            { return measured; }

    /** The sum over all frames. */
    double energy (int band) const                      { return left[(std::size_t) band] + right[(std::size_t) band]; }

    /** From 1, the same in both channels, over 0, unrelated, to -1, opposite. For the bands from
        first up to last; 1 if they are silent. */
    float correlation (int first = 0, int last = numBands) const;

    /** The part of the energy that is lost in mono, from 0 to 1. */
    float sideShare() const;

private:
    static constexpr int size = 8192, hop = 2048;       // long enough to tell the lowest third octaves apart

    Fft fft { size };
    std::vector<int> bandOfBin;
    std::array<AlignedVector, 2> history, spectra;
    AlignedVector window, windowed;
    int position = 0, untilNext = hop;
    double scale = 1;
    std::vector<Frame> measured;
    std::array<double, numBands> left {}, right {}, cross {};

    void analyze();
};

/** Where one sound covers another: they play together there, and the other is clearly louder. */
struct Masking
{
    float lowest = 0, highest = 0;                      // Hz
    float share = 0;                                    // of the time that the covered sound plays there
};

/** An estimate from levels alone, for sounds measured over the same time. Looks only where the
    covered sound has most of its energy. Its share is 0 if nothing is covered. */
Masking maskingOf (const BandLevels& covered, const BandLevels& by, float gainOfCovered = 1, float gainOfOther = 1);
}
