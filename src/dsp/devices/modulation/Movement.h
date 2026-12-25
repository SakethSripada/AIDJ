#pragma once

#include "ModulationParameters.h"
#include "dsp/control/Smoother.h"
#include "dsp/core/Sine.h"
#include <utility>

namespace spritz::dsp::modulation
{
/** Movement is worked out once per tick and drawn through as a smooth curve in between. */
inline constexpr int tickLength = 16;

/** -1 to 1 for a position in cycles. A square's edges take a fourteenth of a cycle each. */
inline double shapeAt (Shape shape, double cycles, std::uint64_t seed = 0)
{
    switch (shape)
    {
        case Shape::sine:       return sineOfTurns (cycles);
        case Shape::triangle:   return Lfo::shapeAt ({ .shape = LfoShape::triangle }, cycles, 0);
        case Shape::random:     return Lfo::shapeAt ({ .shape = LfoShape::smoothRandom }, cycles * 2.0, seed);
        case Shape::square:     return std::clamp (4.5 * sineOfTurns (cycles), -1.0, 1.0);
    }

    return 0;
}

/** Values that follow what they are told once per tick along a curve without corners. When the
    movement jumps, because the song was moved or another shape was chosen, they glide over. */
template <std::size_t size>
class Glides
{
public:
    /** How many ticks ahead of the curve aim() has to be. */
    static constexpr int ticksAhead = 2;

    void prepare (double sampleRate, double glideSeconds)
    {
        glideStep = std::min (1.0, tickLength / (glideSeconds * sampleRate));
        reset();
    }

    void reset()            { isFresh = true; offsets = {}; remaining = 0; }

    /** The next call to aim() begins a glide. */
    void jump()             { hasJumped = ! isFresh; }

    /** Call at the start of a tick. */
    void aim (std::array<double, size> next)
    {
        if (isFresh)
        {
            points = { next, next, next, next };
            isFresh = hasJumped = false;
        }

        if (std::exchange (hasJumped, false))
        {
            for (std::size_t i = 0; i < size; ++i)
                offsets[i] = points[3][i] - next[i];

            remaining = 1;
        }

        remaining = std::max (0.0, remaining - glideStep);
        const double share = remaining * remaining * (3.0 - 2.0 * remaining);
        points[0] = points[1];
        points[1] = points[2];
        points[2] = points[3];

        for (std::size_t i = 0; i < size; ++i)
        {
            points[3][i] = next[i] + offsets[i] * share;

            // The cubic through the two middle points whose slopes there are those of their neighbors.
            const double from = points[1][i], to = points[2][i];
            const double leaving = 0.5 * (to - points[0][i]), arriving = 0.5 * (points[3][i] - from);
            curves[i] = { from, leaving, 3.0 * (to - from) - 2.0 * leaving - arriving, 2.0 * (from - to) + leaving + arriving };
        }
    }

    /** `within` is the sample's place in the tick. */
    double at (std::size_t i, int within) const
    {
        const auto& c = curves[i];
        const double t = within * (1.0 / tickLength);
        return c[0] + t * (c[1] + t * (c[2] + t * c[3]));
    }

private:
    std::array<std::array<double, size>, 4> points {};
    std::array<std::array<double, 4>, size> curves {};
    std::array<double, size> offsets {};
    double remaining = 0, glideStep = 1;
    bool isFresh = true, hasJumped = false;
};

/** A knob, eased once per tick. */
class TickValue
{
public:
    void prepare (double sampleRate, double seconds)    { value.prepare (sampleRate / tickLength, seconds); }
    void snap (double target)                           { value.snap (target); }
    double next (double target)                         { value.setTarget (target); return value.next(); }

private:
    SoftSmoother value;
};

struct Chunk
{
    /** Up to the rest of a tick. `ahead` has no latency yet; `dry` is late by the device's. */
    std::array<const float*, 2> ahead, dry;
    std::array<float*, 2> output;
    int numSamples = 0;
    int within = 0;                 // place of the first sample in the tick
    bool hasJumped = false;         // the movement isn't where it would have been; true once
    double cycles = 0;              // position of the movement, at the time that Glides aim for
    double cyclesPerSecond = 0;
    double seconds = 0;             // since the start, for what doesn't follow the rate
};

/** One kind of effect. Its output is the finished sound, with the original in it where that is
    part of the effect. */
class Movement
{
public:
    virtual ~Movement() = default;

    /** Allocates. `latency` is what `dry` is late by. */
    virtual void prepare (double sampleRate, int latency) = 0;

    /** Starts anew with every value where the knobs are. */
    virtual void reset (const Values&) = 0;
    virtual void process (const Chunk&, const Values&) = 0;
};
}
