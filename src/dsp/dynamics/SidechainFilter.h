#pragma once

#include "dsp/control/Smoother.h"
#include "dsp/filter/Svf.h"
#include <array>

namespace spritz::dsp
{
/** Shapes what a compressor's detector hears: a 24 dB/oct high-pass, a bell and a 12 dB/oct
    low-pass. Each stage is skipped while it has no effect. */
class SidechainFilter
{
public:
    static constexpr float highPassOff = 10.0f, lowPassOff = 22000.0f;

    struct Settings
    {
        float highPassHz = highPassOff, lowPassHz = lowPassOff;
        float bellHz = 1000, bellDb = 0, bellQ = 1;
    };

    void prepare (double sampleRate);
    void reset();
    void setSettings (const Settings&);
    void process (float* const* channels, int numSamples);

private:
    struct Channel
    {
        Svf highPass[2], bell, lowPass;
    };

    void updateHighPass (float hz);
    void updateBell();
    void updateLowPass (float hz);

    double sampleRate = 48000;
    FrequencySmoother highPassHz, lowPassHz, bellHz;
    LinearSmoother bellDb, bellQ;
    bool isHighPassOn = false, isBellOn = false, isLowPassOn = false;
    Svf::Coefficients highPass[2], bell, lowPass;
    std::array<Channel, 2> filters;
};
}
