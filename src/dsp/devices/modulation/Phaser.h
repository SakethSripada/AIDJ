#pragma once

#include "Movement.h"
#include "dsp/core/FastMath.h"
#include "dsp/filter/BandLimiter.h"
#include "dsp/nonlinear/LoopSaturator.h"

namespace spritz::dsp::modulation
{
/** A chain of first-order all-pass filters, mixed with its input. Where the chain has turned the
    phase by half a cycle there is a notch, one for every two stages.

    The feedback has no delay in it: what goes in is solved for together with what comes back. The
    notches therefore stay where they are at any feedback, and it stays stable. */
class Phaser final : public Movement
{
public:
    static constexpr int maxStages = 24;

    void prepare (double sampleRate, int latency) override;
    /** Also takes over the number of stages, which can't change while it is heard. */
    void reset (const Values&) override;
    void process (const Chunk&, const Values&) override;

private:
    void beginTick (const Chunk&, const Values&);

    std::size_t numStages = 6;
    double sampleRate = 48000;
    std::array<Double2, maxStages> states {};
    std::array<LoopSaturator, 2> saturators;
    TickValue middle, reach, width;
    Glides<2> octaves;                                      // log2 of the corner frequency
    LinearSmoother regeneration;
    BandLimiter filter;
    bool isFresh = true;
};
}
