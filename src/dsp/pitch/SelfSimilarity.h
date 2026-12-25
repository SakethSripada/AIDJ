#pragma once

#include "dsp/spectral/Fft.h"
#include <vector>

namespace spritz::dsp
{
template <int numTaps> class FixedSincTable;

/** How well a stretch of audio matches itself at every lag: 1 where it repeats exactly, 0 where
    it is unrelated. This is the normalized square difference of McLeod and Wyvill, "A Smarter Way
    to Find Pitch". */
class SelfSimilarity
{
public:
    /** Allocates. Lags may reach up to the length of the window. */
    SelfSimilarity (std::size_t windowLength, std::size_t longestLag);

    /** False, and nothing to read, if the audio is as good as silent. */
    bool measure (const float* audio);

    /** RMS level of the last window. */
    double level() const                                { return rms; }

    std::size_t size() const                            { return similarity.size(); }
    double operator[] (std::size_t lag) const           { return similarity[lag]; }

    struct Summit { double lag, height; };

    /** The top of the parabola through a peak and its neighbors. The samples alone would miss
        the peaks of high notes, whose periods are only a few samples long. */
    Summit summit (std::size_t lag) const;

    /** The same, more exactly and for more work: a parabola makes narrow peaks between two samples too low.
        Meant for audio without the top third of what its rate could hold. */
    Summit exactSummit (std::size_t lag) const;

    /** Calls a function with the highest place between any two crossings of zero, in order. The
        peak at zero lag says nothing, so it is left out. */
    template <typename Function>
    void forEachPeak (std::size_t shortestLag, std::size_t longestLag, Function&& function) const
    {
        std::size_t lag = 1;

        while (lag < longestLag && similarity[lag] > 0.0)
            ++lag;

        while (lag < longestLag)
        {
            while (lag < longestLag && similarity[lag] <= 0.0)
                ++lag;

            auto best = lag;

            for (; lag < longestLag && similarity[lag] > 0.0; ++lag)
                if (similarity[lag] > similarity[best])
                    best = lag;

            if (best >= shortestLag && best < longestLag)
                function (best);
        }
    }

private:
    double between (double lag) const;

    std::size_t window;
    Fft fft;
    AlignedVector centered, spectrum, repeats;
    std::vector<double> similarity;
    const FixedSincTable<16>* table;
    double rms = 0;
};
}
