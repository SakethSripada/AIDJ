#include "Flanger.h"

namespace spritz::dsp::modulation
{
namespace
{
constexpr double octavesEachWay = 2.5;
constexpr double longestSeconds = 0.0101 * 5.66;            // the longest middle, 2.5 octaves up
}

void Flanger::prepare (double newSampleRate, int newLatency)
{
    sampleRate = newSampleRate;
    latency = newLatency;
    ahead = latency - SincDelayLine::minInterpolatedDelay;

    for (auto& s : sides)
    {
        s.line.prepare ((int) (longestSeconds * sampleRate) + 2 * latency);
        s.direct.prepare (latency);
        s.blocker.prepare (sampleRate);
    }

    input.prepare (sampleRate);
    delays.prepare (sampleRate, 0.05);
    for (auto* v : { &middle, &amount, &width }) v->prepare (sampleRate, 0.05);
    regeneration.prepare (sampleRate, 0.02);
}

void Flanger::reset (const Values& values)
{
    for (auto& s : sides)
    {
        s.line.reset();
        s.direct.reset();
        s.saturator.reset();
        s.blocker.reset();
    }

    input.reset (values);
    delays.reset();
    regeneration.snap (values[feedback] * 0.01f);
    isFresh = true;
}

void Flanger::beginTick (const Chunk& chunk, const Values& values)
{
    input.set (values);
    regeneration.setTarget (values[feedback] * 0.01f);

    if (std::exchange (isFresh, false))
    {
        middle.snap (std::log2 (values[flangerDelay]));
        amount.snap (values[depth] * 0.01);
        width.snap (values[spread] * 0.01);
    }

    const double octave = middle.next (std::log2 (values[flangerDelay])), deep = amount.next (values[depth] * 0.01);
    const double wide = width.next (values[spread] * 0.01), milliseconds = 0.001 * sampleRate;
    std::array<double, 2> next;

    for (std::size_t side = 0; side < 2; ++side)
    {
        const double at = shapeAt ((Shape) (int) values[shape], chunk.cycles + 0.5 * wide * (double) side, side);
        next[side] = ahead > 0 ? std::clamp (std::exp2 (octave) * milliseconds * deep * at, -ahead, ahead)
                               : std::exp2 (octave + octavesEachWay * deep * at) * milliseconds;
    }

    if (chunk.hasJumped) delays.jump();
    delays.aim (next);
}

void Flanger::process (const Chunk& chunk, const Values& values)
{
    if (chunk.within == 0)
        beginTick (chunk, values);

    const double shortest = SincDelayLine::minInterpolatedDelay;

    for (int n = 0; n < chunk.numSamples; ++n)
    {
        // Near full feedback the peaks would tower over everything.
        const float loop = regeneration.next(), scale = 1.0f - 0.7f * std::abs (loop);
        std::array<float, 2> in {}, back {}, late {};

        for (std::size_t i = 0; i < 2; ++i)
        {
            auto& s = sides[i];
            late[i] = (float) delays.at (i, chunk.within + n);

            // Reading comes before writing, so the newest sample is already one old.
            back[i] = loop == 0.0f ? 0.0f : loop * s.line.readNear (ahead + late[i] - 1.0);
            in[i] = scale * chunk.ahead[i][n];
        }

        std::array<float, 2> aged = in;
        input.process (aged[0], aged[1]);

        for (std::size_t i = 0; i < 2; ++i)
        {
            auto& s = sides[i];
            const float again = (float) s.blocker.process (s.saturator.process (back[i], 0.0f));
            s.line.push (aged[i] + again);
            s.direct.push (in[i] + again);
            chunk.output[i][n] = 0.70710678f * (s.direct.read (latency) + s.line.read (std::max (shortest, latency + (double) late[i])));
        }
    }
}
}
