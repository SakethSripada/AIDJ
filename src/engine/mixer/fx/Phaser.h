#pragma once

#include "dsp/devices/modulation/Phaser.h"
#include "engine/mixer/fx/Insert.h"
#include "engine/mixer/fx/LowKeeper.h"

namespace spritz::engine::mix
{
/** Six all-pass stages, whose three notches wander in time with the set. */
class Phaser final : public Insert
{
public:
    enum Setting { period, depth, feedback };

    explicit Phaser (double sampleRate);
    void reset() override;
    void process (StereoBlock&, const FxInput&) override;

private:
    dsp::modulation::Phaser movement;
    dsp::modulation::Values values {};
    LowKeeper lows;
    double sampleRate, expected = 0;        // where the movement would be if nothing jumped
};
}
