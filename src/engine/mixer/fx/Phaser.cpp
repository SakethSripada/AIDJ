#include "engine/mixer/fx/Phaser.h"

namespace aidj::engine::mix
{
namespace mod = dsp::modulation;

Phaser::Phaser (double rate) : sampleRate (rate)
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = mod::table[i].defaultValue;

    values[mod::stages] = 6;
    values[mod::center] = 900;
    values[mod::spread] = 25;               // enough width on headphones, and it stays whole in mono
    movement.prepare (sampleRate, 0);
    movement.reset (values);
    lows.prepare (sampleRate, 120);
}

void Phaser::reset()
{
    movement.reset (values);
    lows.reset();
}

void Phaser::process (StereoBlock& block, const FxInput& in)
{
    constexpr double octavesAtFullDepth = 5;
    values[mod::range] = (float) (octavesAtFullDepth * in.setting (depth));
    values[mod::feedback] = 100.0f * in.setting (feedback);

    // Away from its notches the movement comes out louder than it went in, the more so with feedback. This
    // brings it down to 1.5 dB above, which makes up for the notches.
    const auto level = [] (float loop) { return 1.19f * (1.0f - loop) / (1.41421356f * (1.0f - 0.7f * loop)); };
    const Ramp back { level (in.settings[feedback].start), level (in.settings[feedback].end) };

    std::array<std::array<float, quantum>, 2> highs, moved;

    for (int n = 0; n < quantum; ++n)
    {
        const auto i = (std::size_t) n;
        const auto high = lows.highs (dsp::Double2 (block.channels[0][i], block.channels[1][i]));
        highs[0][i] = (float) high.first();
        highs[1][i] = (float) high.second();
    }

    for (int start = 0; start < quantum; start += mod::tickLength)
    {
        mod::Chunk chunk;
        chunk.numSamples = mod::tickLength;

        // The movement is drawn through points that it is told ahead of time.
        const int ahead = mod::Glides<1>::ticksAhead * mod::tickLength;
        const double perTick = mod::tickLength * in.time.beatsPerFrame / in.setting (period);
        chunk.cycles = in.beatAt (start + ahead) / in.setting (period);
        chunk.hasJumped = std::abs (chunk.cycles - expected) > 1.0e-3;
        expected = chunk.cycles + perTick;

        for (std::size_t c = 0; c < 2; ++c)
        {
            chunk.ahead[c] = chunk.dry[c] = highs[c].data() + start;
            chunk.output[c] = moved[c].data() + start;
        }

        movement.process (chunk, values);
    }

    for (std::size_t c = 0; c < 2; ++c)
        for (int n = 0; n < quantum; ++n)
            block.channels[c][(std::size_t) n] += at (in.amount, n) * (at (back, n) * moved[c][(std::size_t) n] - highs[c][(std::size_t) n]);
}
}
