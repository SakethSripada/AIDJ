#pragma once

#include "dsp/control/Smoother.h"
#include "dsp/filter/StereoSection.h"
#include <array>
#include <span>
#include <vector>

namespace spritz::dsp
{
/** Splits a stereo signal into two to six bands with 24 dB/oct slopes.

    Each split turns the phase as an all-pass filter does. The bands that don't go through a
    split get the same turn from an all-pass, so all bands added up are the input with a flat
    response, whatever the frequencies are and while they move. */
class Crossover
{
public:
    static constexpr int maxBands = 6, maxSplits = maxBands - 1;

    /** Allocates. */
    void prepare (double sampleRate, int maxBlockSize);
    void reset();

    /** Frequencies in ascending order, one fewer than there are bands. They glide to new values.
        A different number of them starts the filters afresh, so fade around such a change. */
    void setFrequencies (std::span<const float> hz);

    int numBands() const                                    { return numSplits + 1; }

    /** Takes at most maxBlockSize samples. The bands stay readable until the next call. */
    void process (const float* left, const float* right, int numSamples);

    float* band (int index, std::size_t channel)            { return outputs[(std::size_t) index][channel].data(); }

private:
    struct Split
    {
        FrequencySmoother hz;
        StereoSection::Coefficients lowPass, highPass, allPass;
        std::array<StereoSection, 2> lows, highs;
        std::array<StereoSection, maxSplits - 1> turns;     // one for each band below this split's

        void update (double sampleRate);
    };

    double sampleRate = 48000;
    int numSplits = 1;
    std::array<Split, maxSplits> splits;
    std::array<std::array<std::vector<float>, 2>, maxBands> outputs;
};
}
