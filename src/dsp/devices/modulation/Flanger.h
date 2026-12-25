#pragma once

#include "AgedInput.h"
#include "Movement.h"
#include "dsp/delay/SincDelayLine.h"
#include "dsp/filter/DcBlocker.h"
#include "dsp/nonlinear/LoopSaturator.h"

namespace spritz::dsp::modulation
{
/** The sound and a copy of it a few milliseconds late, which cancel at evenly spaced frequencies.
    As the delay moves, so do the notches.

    What the device reports as latency lets the copy come closer to the original than the delay
    line can read, and with "through zero" ahead of it. The feedback has a tap of its own, because
    it must be exactly as late as the copy, without that latency, for its peaks to stand between
    the notches. */
class Flanger final : public Movement
{
public:
    void prepare (double sampleRate, int latency) override;
    void reset (const Values&) override;
    void process (const Chunk&, const Values&) override;

private:
    struct Side
    {
        SincDelayLine line, direct;
        LoopSaturator saturator;
        DcBlocker<double> blocker;
    };

    void beginTick (const Chunk&, const Values&);

    double sampleRate = 48000, ahead = 0;                   // samples the copy can overtake by
    int latency = 0;
    std::array<Side, 2> sides;
    AgedInput input;
    TickValue middle, amount, width;
    Glides<2> delays;
    LinearSmoother regeneration;
    bool isFresh = true;
};
}
