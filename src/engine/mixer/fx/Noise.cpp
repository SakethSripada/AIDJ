#include "engine/mixer/fx/Noise.h"
#include "dsp/core/Math.h"
#include "dsp/core/Random.h"

namespace spritz::engine::mix
{
namespace
{
// About 3 LU under a track at -14 LUFS: hiss at the top sounds louder than its level says.
constexpr double fullLevel = 0.09;

constexpr double q = 0.8, octavesOfSweep = 5, lowestHz = 150;
}

Noise::Noise (double rate, std::uint64_t s) : sampleRate (rate), seed (s)
{
    // Keeps the rumble out of the way of kick and bass.
    floorShape = dsp::StereoSection::Coefficients::fromSvf (std::tan (dsp::pi * lowestHz / sampleRate), std::sqrt (2.0), 1, 0, 0);
}

void Noise::addTo (StereoBlock& block, const FxInput& in)
{
    const double below = octavesOfSweep * in.setting (sweep) * (1.0 - in.amount.end);
    const double hz = std::clamp (in.setting (tone) * std::exp2 (-below), lowestHz, 0.4 * sampleRate);
    const auto nextShape = dsp::StereoSection::Coefficients::fromSvf (std::tan (dsp::pi * hz / sampleRate), 1.0 / q, 0, 1.0 / q, 0);

    // The band gets wider as it goes up. This keeps its power the same, so that only the amount sets the level.
    const double g = std::tan (dsp::pi * hz / sampleRate), power = (1.0 / 3.0) * (g / q) / (1.0 + g / q + g * g);
    const auto nextLevel = (float) (fullLevel / std::sqrt (power));

    if (std::exchange (expected, in.time.frame + quantum) != in.time.frame)
    {
        band.reset();
        floor.reset();
        shape = nextShape;
        level = nextLevel;
    }

    const auto step = (nextShape + shape.scaled (-1)).scaled (1.0 / quantum);
    const Ramp gain = Ramp { level, nextLevel } * in.amount;
    const double attack = 0.005 * sampleRate * in.time.beatsPerFrame;
    const auto source = [&] (int n, std::uint64_t which) { return dsp::Random::hash (seed + which, (std::uint64_t) (in.time.frame + n)); };

    for (int n = 0; n < quantum; ++n)
    {
        shape = shape + step;

        // More of it the same on both sides than not, so that little is lost in mono.
        const double both = 0.8 * source (n, 0);
        const auto y = floor.process (band.process (dsp::Double2 (both + 0.6 * source (n, 1), both + 0.6 * source (n, 2)), shape), floorShape);

        const double beat = in.beatAt (n), since = beat - std::floor (beat), left = std::max (0.0, 1.0 - since / 0.6);
        const float ducked = in.setting (pump) * (float) (std::min (1.0, since / attack) * left * left);
        const float loudness = at (gain, n) * (1.0f - ducked);

        block.channels[0][(std::size_t) n] += loudness * (float) y.first();
        block.channels[1][(std::size_t) n] += loudness * (float) y.second();
    }

    shape = nextShape;
    level = nextLevel;
}
}
