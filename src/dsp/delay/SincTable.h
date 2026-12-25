#pragma once

#include "dsp/core/Math.h"
#include <array>
#include <vector>

namespace spritz::dsp
{
struct SincRows
{
    int taps, phases;
    double cutoff;                                      // 1 is Nyquist
    double halfWidth;                                   // of the Kaiser window, in samples
    double beta;
};

/** The weights for reading between two samples: phases + 1 rows of one kernel each. In row p,
    tap k applies to the sample k - (taps / 2 - 1) away from the one before the position. */
std::vector<float> makeSincRows (const SincRows&);

/** Kaiser-windowed sinc kernels for reading audio at any speed.

    Reading faster than the original needs a lower cutoff, or the top of the spectrum folds
    back. Each step of the bank covers an eighth of an octave and widens the kernel by the
    same factor, so the transition band stays equally narrow at the output. Keeping 32 taps
    at double speed instead would let it grow from 9 to 18 kHz wide. */
class SincTable
{
public:
    static constexpr int stepsPerOctave = 8;
    static constexpr int baseTaps = 32, maxTaps = 64;
    static constexpr int phases = 512;

    /** Coefficients for one position between two samples. Tap 0 applies to the sample
        numTaps / 2 - 1 before the position. */
    struct Kernel
    {
        const float* here;
        const float* next;                              // the kernel one phase later
        float blend;                                    // from here to next
        int numTaps;
    };

    /** Built on first use, which takes some milliseconds: call it from prepare(). */
    static const SincTable& shared();

    Kernel kernel (int step, double fraction) const
    {
        const auto& bank = banks[(std::size_t) step];
        const double scaled = fraction * phases;
        const int phase = (int) scaled;
        const float* row = bank.coefficients.data() + (std::size_t) (phase * bank.taps);
        return { row, row + bank.taps, (float) (scaled - phase), bank.taps };
    }

    /** The continuous kernel at speed 1, for a distance in samples. Zero from 16 outward. */
    float prototypeAt (double distance) const
    {
        const double scaled = (distance < 0 ? -distance : distance) * phases;

        if (scaled >= baseTaps / 2 * phases)
            return 0;

        const auto index = (std::size_t) scaled;
        const float blend = (float) (scaled - (double) index);
        return prototype[index] + (prototype[index + 1] - prototype[index]) * blend;
    }

private:
    SincTable();

    struct Bank
    {
        int taps = 0;
        std::vector<float> coefficients;                // phases + 1 rows
    };

    std::array<Bank, stepsPerOctave + 1> banks;
    std::vector<float> prototype;
};
}
