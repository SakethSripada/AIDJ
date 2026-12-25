#pragma once

#include "dsp/core/Simd.h"
#include <array>
#include <vector>

namespace spritz::dsp
{
/** Sinc kernels with a fixed number of taps, for reading a signal that is still arriving. A
    kernel that widens with speed, as SincTable's do, would need samples that aren't there
    yet. These give up some treble instead when reading faster than real time.

    Whole-sample positions at normal speed return the sample itself. Available with 8, 16
    and 32 taps. */
template <int numTaps>
class FixedSincTable
{
public:
    /** The first call builds the table, so make it from prepare(). */
    static const FixedSincTable& shared();

    /** The kernel set that keeps aliasing down when reading at this speed. */
    int cutoffFor (double speed) const;

    /** Fills `kernel` with the weights for a position `fraction` (0 to 1) past the center
        sample. Apply them to the samples from center - numTaps / 2 + 1 upward. */
    void kernelAt (double fraction, int cutoff, float* kernel) const
    {
        const auto& rows = banks[(std::size_t) cutoff];
        const double scaled = fraction * numPhases;
        const int phase = (int) scaled;
        const float t = (float) (scaled - phase);
        const float* a = rows.data() + (std::size_t) phase * numTaps;
        const float* b = a + (phase < numPhases ? numTaps : 0);

        for (int i = 0; i < numTaps; ++i)
            kernel[i] = a[i] + t * (b[i] - a[i]);
    }

    /** Four running sums, so that compilers can use vector instructions without being
        allowed to reorder floating point sums. */
    static float dot (const float* x, const float* kernel)
    {
        float sum[4] {};

        for (int i = 0; i < numTaps; i += 4)
            for (int j = 0; j < 4; ++j)
                sum[j] += x[i + j] * kernel[i + j];

        return (sum[0] + sum[1]) + (sum[2] + sum[3]);
    }

    /** `center` points at the sample just before the position to read. */
    float read (const float* center, double fraction, int cutoff = 0) const
    {
        const double scaled = fraction * numPhases;
        const int phase = (int) scaled;
        const Float4 blend = (float) (scaled - phase);
        const float* a = banks[(std::size_t) cutoff].data() + (std::size_t) phase * numTaps;
        const float* b = a + (phase < numPhases ? numTaps : 0);
        const float* x = center - numTaps / 2 + 1;
        Float4 sum = 0.0f;

        for (int i = 0; i < numTaps; i += 4)
        {
            const Float4 here = Float4::load (a + i);
            sum = sum + Float4::load (x + i) * (here + (Float4::load (b + i) - here) * blend);
        }

        alignas (16) std::array<float, 4> lanes;
        sum.store (lanes.data());
        return (lanes[0] + lanes[1]) + (lanes[2] + lanes[3]);
    }

    /** Reads two channels at one position, which costs little more than reading one. */
    std::array<float, 2> read (const float* left, const float* right, double fraction, int cutoff) const
    {
        const double scaled = fraction * numPhases;
        const int phase = (int) scaled;
        const Float4 blend = (float) (scaled - phase);
        const float* a = banks[(std::size_t) cutoff].data() + (std::size_t) phase * numTaps;
        const float* b = a + (phase < numPhases ? numTaps : 0);
        left -= numTaps / 2 - 1;
        right -= numTaps / 2 - 1;
        Float4 sumLeft = 0.0f, sumRight = 0.0f;

        for (int i = 0; i < numTaps; i += 4)
        {
            const Float4 here = Float4::load (a + i), weights = here + (Float4::load (b + i) - here) * blend;
            sumLeft = sumLeft + weights * Float4::load (left + i);
            sumRight = sumRight + weights * Float4::load (right + i);
        }

        // Adds up the lanes of both sums at once.
        const Float4 pairs = interleaveLow (sumLeft, sumRight) + interleaveHigh (sumLeft, sumRight);
        alignas (16) std::array<float, 4> lanes;
        pairs.store (lanes.data());
        return { lanes[0] + lanes[2], lanes[1] + lanes[3] };
    }

private:
    FixedSincTable (int numCutoffs, double kaiserBeta);

    static constexpr int numPhases = 512;
    std::vector<std::vector<float>> banks;
};
}
