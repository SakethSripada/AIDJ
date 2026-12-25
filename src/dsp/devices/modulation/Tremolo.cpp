#include "Tremolo.h"

namespace spritz::dsp::modulation
{
namespace
{
constexpr double splitHz = 700.0;

/** Each shape is at its loudest on the beat. The square one has just risen there. */
constexpr double startOf (Shape s)     { return s == Shape::square ? 0.036 : 0.25; }
}

void Tremolo::prepare (double newSampleRate, int)
{
    sampleRate = newSampleRate;
    const double g = std::tan (pi * splitHz / sampleRate);
    splitShare = g / (1.0 + g);
    levels.prepare (sampleRate, 0.03);
    amount.prepare (sampleRate, 0.03);
    apart.prepare (sampleRate, 0.03);
}

void Tremolo::reset (const Values&)
{
    lows = {};
    levels.reset();
    isFresh = true;
}

void Tremolo::beginTick (const Chunk& chunk, const Values& values)
{
    if (std::exchange (isFresh, false))
    {
        amount.snap (values[depth] * 0.01);
        apart.snap (values[panning] * 0.005);
    }

    const double deep = amount.next (values[depth] * 0.01), turn = apart.next (values[panning] * 0.005);
    std::array<double, 3> next;
    next[2] = deep;

    for (std::size_t side = 0; side < 2; ++side)
    {
        // One random movement serves both sides, turned over for the right one as it pans.
        const double sign = side == 1 ? 1.0 - 4.0 * turn : 1.0;
        const auto s = (Shape) (int) values[shape];
        const double at = s == Shape::random ? sign * shapeAt (s, chunk.cycles, 1) : shapeAt (s, chunk.cycles + startOf (s) + turn * (double) side);
        next[side] = deep * 0.5 * (1.0 - at);
    }

    if (chunk.hasJumped) levels.jump();
    levels.aim (next);
}

void Tremolo::process (const Chunk& chunk, const Values& values)
{
    if (chunk.within == 0)
        beginTick (chunk, values);

    for (std::size_t side = 0; side < 2; ++side)
        for (int n = 0; n < chunk.numSamples; ++n)
        {
            const double x = chunk.dry[side][n], down = levels.at (side, chunk.within + n);

            if (! isHarmonic)
            {
                chunk.output[side][n] = (float) (x * (1.0 - down));
                continue;
            }

            // First-order halves, which add up to the sound itself where neither is turned down.
            const double change = (x - lows[side]) * splitShare, low = lows[side] + change;
            lows[side] = low + change;
            const double deep = levels.at (2, chunk.within + n);
            chunk.output[side][n] = (float) (low * (1.0 - down) + (x - low) * (1.0 - deep + down));
        }
}
}
