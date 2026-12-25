#pragma once

#include "dsp/devices/crush/CrushDevice.h"
#include "engine/mixer/fx/Insert.h"

namespace spritz::engine::mix
{
/** Samples the sound again, coarsely. The device works ten samples behind, so the whole sound moves
    back by a fifth of a millisecond while this is on. */
class Crush final : public Insert
{
public:
    enum Setting { rate, bits, drive };

    explicit Crush (double sampleRate);
    void reset() override                       { isFresh = true; }
    void process (StereoBlock&, const FxInput&) override;

private:
    void set (dsp::crush::Parameter, float value);

    dsp::CrushDevice device;
    std::array<float, dsp::crush::numParameters> sent {};
    bool isFresh = true;
};
}
