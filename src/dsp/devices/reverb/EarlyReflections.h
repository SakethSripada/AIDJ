#pragma once

#include "dsp/devices/reverb/ReverbSpaces.h"

namespace spritz::dsp::reverb
{
/** The first echoes off the walls: twelve per side, denser and quieter as they go on. */
class EarlyReflections
{
public:
    void prepare (double sampleRate);
    void reset();

    void setSpace (Mode, double size);
    void setDecay (const DecayTimes&);

    void beginGrid (float glideCoefficient);

    /** Adds to the output. */
    void process (const float* left, const float* right, float* outLeft, float* outRight, GridSpan);

private:
    void updateGains();

    std::array<SincDelayLine, 2> lines;
    FadingLengths<EarlyLengths> lengths;
    std::array<std::array<float, earlyTapsPerSide>, 2> gains {}, goals {};
    DecayTimes decay;
    double sampleRate = 48000;
};
}
