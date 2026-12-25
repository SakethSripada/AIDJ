#pragma once

#include "Movement.h"

namespace spritz::dsp::modulation
{
/** The level goes up and down, on both sides together or by turns. The harmonic kind moves the lows
    and the highs against each other instead, as some old amplifiers do. */
class Tremolo final : public Movement
{
public:
    explicit Tremolo (Type t) : isHarmonic (t == Type::harmonicTremolo) {}

    void prepare (double sampleRate, int latency) override;
    void reset (const Values&) override;
    void process (const Chunk&, const Values&) override;

private:
    void beginTick (const Chunk&, const Values&);

    const bool isHarmonic;
    double sampleRate = 48000, splitShare = 0;
    std::array<double, 2> lows {};
    TickValue amount, apart;
    Glides<3> levels;                                       // how far each side is down, and the depth
    bool isFresh = true;
};
}
