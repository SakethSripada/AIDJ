#include "Phaser.h"

namespace spritz::dsp::modulation
{
void Phaser::prepare (double newSampleRate, int)
{
    sampleRate = newSampleRate;
    octaves.prepare (sampleRate, 0.05);
    for (auto* v : { &middle, &reach, &width }) v->prepare (sampleRate, 0.03);
    regeneration.prepare (sampleRate, 0.02);
    filter.prepare (sampleRate);
}

void Phaser::reset (const Values& values)
{
    numStages = (std::size_t) (2 * std::clamp ((int) std::lround (values[stages] * 0.5f), 1, maxStages / 2));
    states = {};
    for (auto& s : saturators) s.reset();
    octaves.reset();
    regeneration.snap (values[feedback] * 0.01f);
    filter.setHighCut (values[highCut], values[highCut] < highCutOff);
    filter.reset();
    isFresh = true;
}

void Phaser::beginTick (const Chunk& chunk, const Values& values)
{
    regeneration.setTarget (values[feedback] * 0.01f);
    filter.setHighCut (values[highCut], values[highCut] < highCutOff);

    if (std::exchange (isFresh, false))
    {
        middle.snap (std::log2 (values[center]));
        reach.snap (values[range] * 0.5);
        width.snap (values[spread] * 0.01);
    }

    const double octave = middle.next (std::log2 (values[center])), far = reach.next (values[range] * 0.5);
    const double wide = width.next (values[spread] * 0.01);
    std::array<double, 2> next;

    for (std::size_t side = 0; side < 2; ++side)
        next[side] = octave + far * shapeAt ((Shape) (int) values[shape], chunk.cycles + 0.5 * wide * (double) side, side);

    if (chunk.hasJumped) octaves.jump();
    octaves.aim (next);
}

void Phaser::process (const Chunk& chunk, const Values& values)
{
    if (chunk.within == 0)
        beginTick (chunk, values);

    const auto corner = [&] (std::size_t side, int n)
    {
        return fastTanPi (std::min (0.45, fastExp2 (octaves.at (side, chunk.within + n)) / sampleRate));
    };

    for (int n = 0; n < chunk.numSamples; ++n)
    {
        // Each stage makes y = turn x + kept s of its state s.
        const Double2 g (corner (0, n), corner (1, n)), share = Double2 (1.0) / (Double2 (1.0) + g);
        const Double2 turn = (g - 1.0) * share, kept = share * 2.0, step = g * share;

        Double2 stored, through = 1.0;
        for (std::size_t i = 0; i < numStages; ++i)
        {
            stored = stored * turn + states[i] * kept;
            through *= turn;
        }

        const double loop = regeneration.next();
        const Double2 dry (chunk.dry[0][n], chunk.dry[1][n]);
        const Double2 solved = (dry * (1.0 - 0.7 * std::abs (loop)) + stored * loop) / (Double2 (1.0) - through * loop);
        const Double2 input (saturators[0].process ((float) solved.first(), 0.0f), saturators[1].process ((float) solved.second(), 0.0f));

        Double2 y = input;
        for (std::size_t i = 0; i < numStages; ++i)
        {
            const Double2 change = (y - states[i]) * step, low = states[i] + change;
            states[i] = low + change;
            y = low * 2.0 - y;
        }

        float left = (float) y.first(), right = (float) y.second();
        filter.process (left, right);
        chunk.output[0][n] = 0.70710678f * ((float) input.first() + left);
        chunk.output[1][n] = 0.70710678f * ((float) input.second() + right);
    }
}
}
