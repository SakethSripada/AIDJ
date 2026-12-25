#pragma once

#include "AgedInput.h"
#include "Movement.h"
#include "dsp/delay/SincDelayLine.h"

namespace spritz::dsp::modulation
{
/** Copies of the sound that come a little late, by a time that keeps changing, which bends their
    pitch up and down: chorus, ensemble, dimension, vibrato and doubler. */
class Copies final : public Movement
{
public:
    static constexpr int maxVoices = 8;                     // on each side
    static constexpr double longestSeconds = 0.09;

    explicit Copies (Type t) : type (t) {}

    void prepare (double sampleRate, int latency) override;
    void reset (const Values&) override;
    void process (const Chunk&, const Values&) override;

    /** How the copies move, without what eases it. The drawing uses it as well. */
    struct Movements
    {
        Type type;
        int numVoices = 1;
        double base = 0, swing = 0, width = 0;              // seconds, seconds, 0 to 1
        double ahead = 0;                                   // seconds that a doubled voice may overtake the original by

        /** Seconds that a copy is late. The doubler goes by time, the others by their cycle. */
        double delayAt (int voice, int side, Shape, double cycles, double seconds) const;
    };

    static Movements movementsFor (Type, const Values&, double cyclesPerSecond);

private:
    struct Levels
    {
        double own = 1, across = 0, original = 1;
    };

    Levels levelsFor (const Values&) const;
    float gainOf (int voice) const;
    void beginTick (const Chunk&, const Values&);
    void snap (const Movements&, const Values&);

    const Type type;
    double sampleRate = 48000;
    int latency = 0;
    std::array<SincDelayLine, 2> lines;
    AgedInput input;

    Movements movements { type };                           // eased
    TickValue baseValue, swingValue, widthValue;
    Glides<2 * maxVoices> delays;                           // samples, for both sides of each voice
    std::array<LinearSmoother, maxVoices> gains;
    LinearSmoother own, across, original;
    bool isFresh = true;                                    // the first tick starts where the knobs are
};
}
