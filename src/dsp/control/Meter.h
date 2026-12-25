#pragma once

#include "dsp/core/Math.h"
#include <atomic>

namespace spritz::dsp
{
/** Publishes a peak to other threads. It rises at once and falls exponentially, so a
    display that polls slowly still sees short peaks. */
class PeakMeter
{
public:
    void prepare (double newSampleRate, double releaseSeconds = 0.3)
    {
        sampleRate = newSampleRate;
        release = releaseSeconds;
        reset();
    }

    void reset()
    {
        held = 0;
        shown.store (0, std::memory_order_relaxed);
    }

    /** Call once per block with the largest value in it. */
    void update (float peak, int numSamples)
    {
        if (numSamples == 0)
            return;

        held *= std::exp (-numSamples / (release * sampleRate));
        held = std::max (held, (double) peak);
        shown.store ((float) held, std::memory_order_relaxed);
    }

    float value() const     { return shown.load (std::memory_order_relaxed); }

private:
    double sampleRate = 48000, release = 0.3, held = 0;
    std::atomic<float> shown { 0 };
};
}
