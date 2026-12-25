#pragma once

#include "dsp/delay/FeedbackNetwork.h"
#include "dsp/devices/reverb/ReverbSpaces.h"

namespace spritz::dsp::reverb
{
/** The dense part of the room, hall and ambient modes: a diffuser into a feedback network. */
class RoomTail
{
public:
    void prepare (double sampleRate);
    /** Settles all moving values. Clearing the lines is the owner's job, see forEachLine(). */
    void restart();

    void setSpace (Mode, double size, double decaySeconds);
    void setDecay (const DecayTimes&, bool frozen);
    void setDiffusion (float amount)                            { diffuser.setAmount (amount); }
    void setModulation (double hz, double depthSamples, double depthRadians);

    void beginGrid (float glideCoefficient);
    void process (const float* left, const float* right, float* outLeft, float* outRight, GridSpan);

    template <typename Function>
    void forEachLine (Function&& function)
    {
        diffuser.forEachLine (function);
        network.forEachLine (function);
    }

private:
    void updateDecay();
    void updateModulation();

    Diffuser diffuser;
    FeedbackNetwork network;
    FadingLengths<TailLengths> lengths;
    DecayTimes decay;
    double sampleRate = 48000, modulationHz = 0.5, modulationDepth = 0, modulationTurn = 0;
    bool isFrozen = false;
};
}
