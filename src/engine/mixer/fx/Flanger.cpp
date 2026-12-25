#include "engine/mixer/fx/Flanger.h"
#include "dsp/core/Sine.h"

namespace spritz::engine::mix
{
namespace
{
constexpr double shortest = 0.0004, longest = 0.008, bassBelow = 120;
}

Flanger::Flanger (double rate) : sampleRate (rate)
{
    for (auto& l : lines) l.prepare ((int) (longest * sampleRate) + 16);
    for (auto& b : blockers) b.prepare (sampleRate);
    lows.prepare (sampleRate, bassBelow);
}

void Flanger::reset()
{
    for (auto& l : lines) l.reset();
    for (auto& b : blockers) b.reset();
    lows.reset();
    isFresh = true;
}

double Flanger::delayAt (double beat, double periodBeats, double deep) const
{
    // Moves evenly in octaves. On the beat it is at the top, then the notches come down and go up again.
    const double down = 0.5 - 0.5 * dsp::sineOfTurns (beat / periodBeats + 0.25);
    return sampleRate * shortest * std::pow (longest / shortest, down * deep);
}

void Flanger::process (StereoBlock& block, const FxInput& in)
{
    const double goal = delayAt (in.beatAt (quantum), in.setting (period), in.setting (depth));

    if (isFresh)
        delay = delayAt (in.time.beat, in.setting (period), in.setting (depth));

    isFresh = false;

    // A setting that jumps would tear the copy, so the delay never moves faster than a tape could.
    constexpr double fastest = 0.25 * quantum;
    const double step = std::clamp (goal - delay, -fastest, fastest) / quantum;

    for (int n = 0; n < quantum; ++n)
    {
        delay += step;
        const float amount = at (in.amount, n), loop = at (in.settings[feedback], n);

        // Equal parts of both cancel fully. The level of the sum stays that of the original, and near
        // full feedback the peaks would tower over everything.
        const float direct = 1.0f - 0.29289322f * amount, copy = 0.70710678f * amount, scale = 1.0f - 0.6f * loop;
        auto& left = block.channels[0][(std::size_t) n];
        auto& right = block.channels[1][(std::size_t) n];
        const auto high = lows.highs (dsp::Double2 (left, right));
        const std::array highs { (float) high.first(), (float) high.second() };
        const std::array sides { &left, &right };

        for (std::size_t c = 0; c < 2; ++c)
        {
            const float late = lines[c].readNear (delay - 1.0);
            lines[c].push (highs[c] * scale + loop * (float) blockers[c].process (late));
            *sides[c] += highs[c] * (direct - 1.0f) + copy * late;
        }
    }
}
}
