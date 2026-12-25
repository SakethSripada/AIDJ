#pragma once

#include "dsp/control/RandomLfo.h"
#include "dsp/delay/LaneBlock.h"
#include "dsp/delay/ReverbDecay.h"

namespace spritz::dsp
{
/** Sixteen delay lines that feed each other: the part of a reverb that makes the tail.

    The lines are joined by a Householder matrix, which keeps all the energy, so the only
    losses are the ones the decay filters are asked for.

    Two slow random movements pass sound from one resonance to another, so that no single one
    rings on: half the lines wander in length, and neighboring lines trade sound through
    rotations. The rotations cost next to nothing and lose nothing. */
class FeedbackNetwork
{
public:
    void prepare (double sampleRate, const LaneLengths& longest);
    /** Settles all moving values. Clearing the lines is the owner's job, see forEachLine(). */
    void restart();

    void setDecay (const DecayTimes& decay, const LaneLengths& lengths)     { filters.setDecay (decay, lengths, lengths, sampleRate); }
    void setLossless()                                                      { filters.setLossless(); }

    /** The depth of the length changes is the most a line moves either way, and that of the
        rotations is an angle. */
    void setModulation (double hz, double depthSamples, double depthRadians);

    /** Call at the start of every grid period. */
    void beginGrid (float glideCoefficient);

    /** Replaces the input with what comes out of the lines. */
    void process (LaneBlock&, GridSpan, const LaneLengths& now, const LaneLengths& next, const LengthFade&);

    template <typename Function>
    void forEachLine (Function&& function)
    {
        for (auto& line : lines)
            function (line);
    }

private:
    void read (std::size_t lane, float* destination, GridSpan, int length) const;

    struct Wander
    {
        RandomLfo lfo;
        double start = 0, step = 0;     // extra delay at the grid's first sample, and its slope
    };

    /** Cosine and sine at the grid's first sample, and their slopes. */
    struct Rotation
    {
        RandomLfo lfo;
        float cosine = 1, sine = 0, cosineStep = 0, sineStep = 0;
    };

    void beginRotations (float glideCoefficient);
    void rotatePairs (LaneBlock&, GridSpan) const;

    std::array<SincDelayLine, numLanes> lines;
    std::array<Wander, numLanes> wander;
    std::array<Rotation, numLanes / 2> rotations;
    DecayFilters<numLanes> filters;
    double sampleRate = 48000, depth = 0, depthGoal = 0, turn = 0, turnGoal = 0;
    float cyclesPerGrid = 0;
};
}
