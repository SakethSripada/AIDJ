#pragma once

#include "dsp/devices/reverb/ReverbDevice.h"
#include "engine/mixer/fx/Insert.h"
#include "engine/mixer/fx/Tail.h"

namespace spritz::engine::mix
{
/** A hall. */
class Reverb
{
public:
    enum Setting { decay, lowCut, highCut };

    explicit Reverb (double sampleRate);

    bool isRinging() const                      { return isRunning; }

    /** Adds the reverb to `output`. The amount has been applied to the input already. */
    void process (const StereoBlock& input, StereoBlock& output, const FxInput&);
    void reset();

private:
    void set (dsp::reverb::Parameter, float value);

    double sampleRate;
    dsp::ReverbDevice device;
    std::array<float, dsp::reverb::numParameters> sent {};
    TailWatch tail;
    bool isRunning = false;
};
}
