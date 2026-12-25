#pragma once

#include "dsp/core/Kaiser.h"
#include "dsp/core/Math.h"
#include <array>
#include <vector>

namespace spritz::dsp::crush
{
/** Rounds off a staircase whose steps fall between two samples. Drawn on the samples alone, each
    step would come up to a sample late, unevenly, which adds tones that have nothing to do with
    the staircase. Instead every step gets the ripple of one that contains nothing above the
    range, centered on where it really is. */
class StepTable
{
public:
    static constexpr int reach = 8;                         // samples on each side

    static const StepTable& shared()                        { static const StepTable steps; return steps; }

    /** Adds to 2 * reach samples what a step of the given height needs, which stands `before`
        (0 to 1) samples ahead of the one at `reach`. */
    void add (double before, float height, float* samples) const
    {
        const double scaled = before * numPhases;
        const auto phase = (std::size_t) std::min (scaled, numPhases - 1.0);
        const auto t = (float) (scaled - (double) phase);
        const float* a = rows.data() + phase * 2 * reach;
        const float* b = a + 2 * reach;

        for (int i = 0; i < 2 * reach; ++i)
            samples[i] += height * (a[i] + t * (b[i] - a[i]));
    }

private:
    static constexpr int numPhases = 128, fineness = 32;

    StepTable()
    {
        // The running sum of a windowed sinc, from -reach - 1 to reach + 1.
        constexpr int length = 2 * (reach + 1) * numPhases;
        std::vector<double> step ((std::size_t) length + 1);
        double sum = 0;

        for (int i = 0; i < length; ++i)
        {
            for (int k = 0; k < fineness; ++k)
            {
                const double x = (i + (k + 0.5) / fineness) / numPhases - (reach + 1);
                sum += 0.92 * sinc (0.92 * x) * kaiserWindow (x / reach, 8.0);
            }
            step[(std::size_t) i + 1] = sum;
        }

        rows.resize ((std::size_t) (numPhases + 1) * 2 * reach);

        for (int phase = 0; phase <= numPhases; ++phase)
            for (int i = 0; i < 2 * reach; ++i)
            {
                // Sample i stands i - reach samples after the one behind the step.
                const int place = (i - reach + reach + 1) * numPhases + phase;
                const double naive = i >= reach ? 1.0 : 0.0;
                rows[(std::size_t) (phase * 2 * reach + i)] = (float) (step[(std::size_t) place] / sum - naive);
            }
    }

    std::vector<float> rows;
};
}
