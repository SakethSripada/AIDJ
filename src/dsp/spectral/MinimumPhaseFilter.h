#pragma once

#include "dsp/spectral/MatrixConvolver.h"

namespace spritz::dsp
{
/** Applies any curve of gain over frequency to stereo audio, without delay, while the curve
    changes all the time. Of all filters with the same curve, one with minimum phase reacts
    soonest, so nothing is heard before an attack.

    Time runs in hops. During a hop the owner fills in logGains() and calls every step of
    work once, in order. The new curve then fades in over the next hop. */
class MinimumPhaseFilter
{
public:
    static constexpr int numSteps = 4;

    /** Allocates. Both are powers of two. A longer filter can be sharper in the lows. */
    void prepare (int hopSize, int filterLength);

    /** Forgets the audio and lets everything through unchanged. */
    void reset();

    int numBins() const                                 { return length / 2 + 1; }

    /** The natural logarithm of the gain at each of numBins() frequencies from zero to half
        the sample rate. Overwritten by the first step. */
    float* logGains()                                   { return buffer.data(); }

    void work (int step);

    /** Must not run past the end of a hop. */
    void process (float* left, float* right, int numSamples);

private:
    void findPhase();
    void findResponse();
    void load (int first, int last);

    int hop = 0, length = 0, position = 0;
    std::unique_ptr<Fft> fft;
    AlignedVector buffer, response;

    // The first hop of the response is applied directly, and the rest by a convolver whose
    // delay of one hop then doesn't matter.
    enum { older, newer, next };                        // the first fades out while the second fades in
    std::array<AlignedVector, 3> heads;                 // in reverse order
    std::array<AlignedVector, 2> history;
    MatrixConvolver tail;
};
}
