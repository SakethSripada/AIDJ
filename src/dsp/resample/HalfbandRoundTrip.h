#pragma once

#include "dsp/core/Double2.h"
#include "dsp/resample/HalfbandDesign.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace spritz::dsp
{
/** Runs part of a device at twice the sample rate, with a few samples of delay. This version
    takes one sample at a time, in double precision, for code whose settings move on every
    sample. HalfbandIir in Halfband.h takes whole blocks at a fraction of the cost.

    The filters are elliptic halfbands split into two chains of all-passes. Going up and
    back down passes the audio band through both chains in turn, so the round trip is itself
    an all-pass: flat in level, with a small phase shift near 20 kHz. Signals meant to be
    mixed must therefore all make the trip. */
class HalfbandRoundTrip
{
public:
    static constexpr int maxStages = 12;

    HalfbandRoundTrip() = default;

    /** Passes 20 kHz, or most of the band at rates too low for that, and rejects images by at
        least 95 dB. What runs at the doubled rate may have a delay of its own, given
        here in samples at the lower rate. */
    explicit HalfbandRoundTrip (double sampleRate, double enclosedDelay = 0)
    {
        const auto design = designHalfbandIir (std::clamp (10000.0 / sampleRate, 0.125, 0.2268), 95);
        numStages = (int) design.size();
        std::copy (design.begin(), design.end(), stages.begin());

        double delay = enclosedDelay;

        for (int i = 0; i < numStages; ++i)
            delay += delayOf (stages[(std::size_t) i]);

        // One more all-pass makes the delay at low frequencies a whole number of samples.
        // Adding more than one sample there makes it add less at the top, where the
        // halfbands delay more, so that transients also land on the reported sample.
        latency = (int) std::ceil (delay + 1.0);
        const double missing = latency - delay;
        alignment = (1.0 - missing) / (1.0 + missing);
    }

    std::array<double, maxStages> stages {};            // even ones belong to the first chain
    int numStages = 0;
    double alignment = 1;
    int latency = 0;                                    // of the round trip, at the lower rate

private:
    static double delayOf (double coefficient)          { return (1.0 - coefficient) / (1.0 + coefficient); }
};

/** The two all-pass chains. One instance serves one direction of one stereo signal. */
class HalfbandChains
{
public:
    void reset()                                        { x1.fill ({}); y1.fill ({}); }

    /** Filters one value through each chain. */
    void process (Double2& even, Double2& odd, const HalfbandRoundTrip& design)
    {
        for (int i = 0; i < design.numStages; i += 2)
        {
            even = step ((std::size_t) i, even, design.stages[(std::size_t) i]);
            odd = step ((std::size_t) i + 1, odd, design.stages[(std::size_t) i + 1]);
        }
    }

private:
    std::array<Double2, HalfbandRoundTrip::maxStages> x1, y1;

    Double2 step (std::size_t i, Double2 x, double coefficient)
    {
        const Double2 y = x1[i] + (x - y1[i]) * coefficient;
        x1[i] = x;
        y1[i] = y;
        return y;
    }
};

class HalfbandUpsampler
{
public:
    void reset()                                        { chains.reset(); }

    std::array<Double2, 2> process (Double2 x, const HalfbandRoundTrip& design)
    {
        std::array<Double2, 2> y { x, x };
        chains.process (y[0], y[1], design);
        return y;
    }

private:
    HalfbandChains chains;
};

/** Includes the stage that aligns the round trip to a whole sample. */
class HalfbandDownsampler
{
public:
    void reset()                                        { chains.reset(); lastInput = lastOutput = {}; }

    Double2 process (Double2 first, Double2 second, const HalfbandRoundTrip& design)
    {
        chains.process (second, first, design);
        const Double2 x = (first + second) * 0.5;
        lastOutput = lastInput + (x - lastOutput) * design.alignment;
        lastInput = x;
        return lastOutput;
    }

private:
    HalfbandChains chains;
    Double2 lastInput, lastOutput;
};
}
