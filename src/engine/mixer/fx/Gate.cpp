#include "engine/mixer/fx/Gate.h"

namespace spritz::engine::mix
{
namespace
{
constexpr double attackSeconds = 0.002, releaseSeconds = 0.006;

/** Bit n is step n. */
constexpr std::array<std::uint16_t, Gate::numPatterns> patterns
{
    0b1111111111111111,                         // every step
    0b1010101010101010,                         // the ones between
    0b0100100101001001,                         // 3 + 3 + 2, twice
    0b1101110111011101,                         // gallop: long, short, short
    0b1011011011011011,                         // two on, one off, across the bar
    0b1111010101010001                          // denser toward the end
};
}

Gate::Gate (double sampleRate)
    : rise (1.0 / (attackSeconds * sampleRate)), fall (1.0 / (releaseSeconds * sampleRate)), attackFrames (attackSeconds * sampleRate)
{
}

double Gate::wanted (double beat, const FxInput& in) const
{
    const double place = beat / in.setting (stepBeats), whole = std::floor (place);
    const auto step = (unsigned) ((std::int64_t) whole & (numSteps - 1));
    const auto& steps = patterns[(std::size_t) std::clamp ((int) std::lround (in.setting (pattern)), 0, numPatterns - 1)];
    return ((steps >> step) & 1u) != 0 && place - whole < std::max (0.02f, in.setting (length)) ? 1 : 0;
}

void Gate::process (StereoBlock& block, const FxInput& in)
{
    for (int n = 0; n < quantum; ++n)
    {
        // Looks ahead by its attack to be open in time.
        const double goal = std::max (wanted (in.beatAt (n), in), wanted (in.beatAt (n) + attackFrames * in.time.beatsPerFrame, in));

        if (opening < 0)
            opening = goal;

        opening = goal > opening ? std::min (goal, opening + rise) : std::max (goal, opening - fall);

        const double curve = opening * opening * (3.0 - 2.0 * opening);
        const float gain = 1.0f - at (in.amount, n) * (float) (1.0 - curve);
        block.channels[0][(std::size_t) n] *= gain;
        block.channels[1][(std::size_t) n] *= gain;
    }
}
}
