#pragma once

#include "FilterParameters.h"
#include "dsp/control/TickSmoother.h"
#include "dsp/nonlinear/SoftSaturator.h"
#include "dsp/resample/HalfbandRoundTrip.h"

namespace spritz::dsp::filter
{
/** Saturation in front of the oversampled models. It takes audio at twice the device's rate
    and works at four times, because a filter that removes a tone's harmonics would leave
    any aliases below the cutoff exposed. Costs nothing but a delay while the drive is zero. */
class DriveStage
{
public:
    using Pair = std::array<Double2, 2>;

    void prepare (double doubledRate, int samplesPerTick)
    {
        halfband = HalfbandRoundTrip (doubledRate);
        amount.prepare (doubledRate, samplesPerTick, 0.004);
        gain.prepare (doubledRate, samplesPerTick, 0.004);
    }

    void reset (const Values& v)
    {
        amount.snap (amountFor (v));
        gain.snap (gainFor (v));
        clear();
        waiting.fill ({});
        position = 0;
    }

    bool beginTick (const Values& v)
    {
        const bool wasSilent = ! isAudible();
        amount.beginTick (amountFor (v));
        gain.beginTick (gainFor (v));

        if (wasSilent && isAudible())
            clear();

        return amount.isMoving() || gain.isMoving();
    }

    /** At the doubled rate. */
    int latencySamples() const                          { return halfband.latency; }

    /** Returns the driven audio and replaces x with the same audio undriven, both delayed alike. */
    Pair process (Pair& x)
    {
        Pair driven;
        const bool audible = isAudible();

        for (std::size_t i = 0; i < 2; ++i)
        {
            const Double2 input = x[i];
            const double wet = amount.next(), drive = gain.next();
            const auto at = (std::size_t) position;
            const Double2 undriven = x[i] = waiting[at];
            waiting[at] = input;
            position = (position + 1) % halfband.latency;

            if (! audible)
            {
                driven[i] = undriven;
                continue;
            }

            auto four = upsampler.process (input * (drive / headroom), halfband);

            for (auto& y : four)
                y = saturator.process (y) * headroom;

            driven[i] = undriven + (downsampler.process (four[0], four[1], halfband) - undriven) * wet;
        }

        return driven;
    }

private:
    static constexpr double headroom = 2.0;

    HalfbandRoundTrip halfband;
    HalfbandUpsampler upsampler;
    HalfbandDownsampler downsampler;
    SoftSaturator saturator;
    TickSmoother amount, gain;
    std::array<Double2, 8> waiting;
    int position = 0;

    static double amountFor (const Values& v)           { return std::min (1.0f, v[Parameter::drive]); }
    static double gainFor (const Values& v)             { return dbToGain (v[Parameter::drive]); }
    bool isAudible() const                              { return amount.isMoving() || amount.value() > 0; }

    void clear()
    {
        upsampler.reset();
        downsampler.reset();
        saturator.reset();
    }
};
}
