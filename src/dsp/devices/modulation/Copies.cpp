#include "Copies.h"
#include "dsp/core/Random.h"

namespace spritz::dsp::modulation
{
namespace
{
/** The steepest a delay may change, which is how far the pitch bends: about 70 cents. It keeps
    fast movement from turning into a siren. */
constexpr double steepest = 0.04;

constexpr double longestSwing = 0.008;                      // seconds
constexpr double driftsPerSecond = 0.7;

/** Seconds that the doubled voices come after each other, so that no two fall together. */
constexpr double stagger[] { 0.0, 0.0053, 0.0117, 0.0161, 0.0029, 0.0086, 0.0141, 0.0187 };

double centsToSlope (double cents)      { return std::exp2 (cents / 1200.0) - 1.0; }

/** Wanders between places on alternating sides of the middle, never faster than 3 per cycle. */
double driftAt (double cycles, std::uint64_t seed)
{
    const double whole = std::floor (cycles), t = cycles - whole;
    const auto place = [seed] (std::int64_t i)
    {
        const double far = 0.6 + 0.4 * std::abs (Random::hash (seed, (std::uint64_t) i));
        return (i & 1) == 0 ? far : -far;
    };
    return std::lerp (place ((std::int64_t) whole), place ((std::int64_t) whole + 1), t * t * (3.0 - 2.0 * t));
}
}

void Copies::prepare (double newSampleRate, int newLatency)
{
    sampleRate = newSampleRate;
    latency = newLatency;

    for (auto& line : lines)
        line.prepare ((int) (longestSeconds * sampleRate) + latency);

    input.prepare (sampleRate);
    delays.prepare (sampleRate, 0.08);
    baseValue.prepare (sampleRate, 0.08);
    swingValue.prepare (sampleRate, 0.05);
    widthValue.prepare (sampleRate, 0.05);

    for (auto& g : gains) g.prepare (sampleRate, 0.03);
    for (auto* g : { &own, &across, &original }) g->prepare (sampleRate, 0.03);
}

Copies::Movements Copies::movementsFor (Type type, const Values& values, double cyclesPerSecond)
{
    const double amount = values[depth] * 0.01, radians = twoPi * std::max (0.001, cyclesPerSecond);
    Movements m { type };
    m.base = values[delay] * 0.001;
    m.width = values[spread] * 0.01;

    switch (type)
    {
        case Type::chorus:
            m.numVoices = std::clamp ((int) std::lround (values[voices]), 1, maxVoices);
            m.swing = amount * std::min (0.004, steepest / radians);
            break;

        case Type::ensemble:
            m.numVoices = 3;
            m.swing = amount * std::min (0.003, steepest / radians);
            break;

        case Type::dimension:
            m.swing = amount * std::min (0.004, steepest / radians);
            break;

        case Type::vibrato:
            m.base = m.swing = amount * std::min (longestSwing, centsToSlope (100.0) / radians);
            break;

        default:                                            // doubler
            m.numVoices = values[throughZero] >= 0.5f ? 1 : std::clamp ((int) std::lround (values[pairs]), 1, 4);
            m.swing = std::min (longestSwing, centsToSlope (values[detune]) / (3.0 * driftsPerSecond));
            m.ahead = values[throughZero] >= 0.5f ? throughZeroSeconds : 0.0;
            break;
    }

    return m;
}

double Copies::Movements::delayAt (int voice, int side, Shape shape, double cycles, double seconds) const
{
    const double mirror = side == 0 ? 1.0 : -1.0, count = numVoices;

    switch (type)
    {
        case Type::chorus:
        {
            // The sides are half a step of the voices apart. A whole one would make them the same.
            const double place = (voice + 0.5 * width * side) / count;
            const double apart = 1.0 + 0.4 * ((voice + 0.5) / count - 0.5) * (side == 0 ? 1.0 : 1.0 - 2.0 * width);
            return std::max (base, swing) * apart + swing * shapeAt (shape, cycles + place, (std::uint64_t) (2 * voice + side));
        }

        case Type::ensemble:
        {
            // A slow swing and one ten times as fast, a third of a turn apart in the three copies.
            const double place = (voice + 0.5 * width * side) / 3.0;
            return std::max (base, 1.2 * swing) + swing * (sineOfTurns (cycles + place) + 0.1 * sineOfTurns (cycles * 10.0 + place));
        }

        case Type::dimension:
            return std::max (base, swing) + swing * mirror * shapeAt (Shape::triangle, cycles);

        case Type::vibrato:
            return base + swing * shapeAt (shape, cycles);

        default:
            break;
    }

    const double drifts = seconds * driftsPerSecond;
    if (ahead > 0)
        return ahead * driftAt (drifts * 0.5, 1);

    // The two of a pair drift apart and together, so that their sum stays in tune.
    const double late = base * (side == 0 ? 1.0 : 1.4) + stagger[2 * voice + side];
    return std::max (late, swing) + swing * mirror * driftAt (drifts * (1.0 - 0.1 * voice) + 0.37 * voice, (std::uint64_t) voice);
}

Copies::Levels Copies::levelsFor (const Values& values) const
{
    const double wide = values[spread] * 0.01;
    Levels levels;

    if (type == Type::ensemble || type == Type::vibrato)
        levels.original = 0;

    // Each side takes away some of what the other one plays, which pushes both outward.
    if (type == Type::dimension)
        levels.across = -0.6 * wide;

    if (type == Type::doubler)
    {
        levels.own = std::cos (0.25 * pi * (1.0 - wide));
        levels.across = std::sin (0.25 * pi * (1.0 - wide));
    }

    // As loud in all as the original, whatever the number of copies.
    const double share = 1.0 / std::sqrt ((levels.own * levels.own + levels.across * levels.across) * (1.0 + levels.original));
    levels.own *= share;
    levels.across *= share;
    levels.original *= std::sqrt (0.5);
    return levels;
}

void Copies::beginTick (const Chunk& chunk, const Values& values)
{
    input.set (values);
    const auto wanted = movementsFor (type, values, chunk.cyclesPerSecond);

    if (std::exchange (isFresh, false))
        snap (wanted, values);

    if (chunk.hasJumped || wanted.numVoices != movements.numVoices)
        delays.jump();

    movements = wanted;
    movements.base = baseValue.next (wanted.base);
    movements.swing = swingValue.next (wanted.swing);
    movements.width = widthValue.next (wanted.width);

    std::array<double, 2 * maxVoices> next {};

    for (int v = 0; v < maxVoices; ++v)
    {
        gains[(std::size_t) v].setTarget (gainOf (v));

        // A voice that is fading out goes on where the last one is.
        for (int side = 0; side < 2; ++side)
            next[(std::size_t) (2 * v + side)] = sampleRate * movements.delayAt (std::min (v, movements.numVoices - 1), side,
                                                                                 (Shape) (int) values[shape], chunk.cycles, chunk.seconds);
    }

    const auto levels = levelsFor (values);
    own.setTarget ((float) levels.own);
    across.setTarget ((float) levels.across);
    original.setTarget ((float) levels.original);
    delays.aim (next);
}

float Copies::gainOf (int voice) const
{
    return voice < movements.numVoices ? (float) (1.0 / std::sqrt ((double) movements.numVoices)) : 0.0f;
}

void Copies::reset (const Values& values)
{
    for (auto& line : lines) line.reset();
    input.reset (values);
    delays.reset();
    isFresh = true;
}

void Copies::snap (const Movements& wanted, const Values& values)
{
    movements = wanted;
    baseValue.snap (wanted.base);
    swingValue.snap (wanted.swing);
    widthValue.snap (wanted.width);

    for (int v = 0; v < maxVoices; ++v)
        gains[(std::size_t) v].snap (gainOf (v));

    const auto levels = levelsFor (values);
    own.snap ((float) levels.own);
    across.snap ((float) levels.across);
    original.snap ((float) levels.original);
}

void Copies::process (const Chunk& chunk, const Values& values)
{
    if (chunk.within == 0)
        beginTick (chunk, values);

    const double shortest = SincDelayLine::minInterpolatedDelay;

    for (int n = 0; n < chunk.numSamples; ++n)
    {
        float left = chunk.ahead[0][n], right = chunk.ahead[1][n];
        input.process (left, right);
        lines[0].push (left);
        lines[1].push (right);

        std::array<float, 2> sum {};

        for (std::size_t v = 0; v < maxVoices; ++v)
        {
            const float gain = gains[v].next();
            if (gain == 0.0f) continue;

            for (std::size_t side = 0; side < 2; ++side)
                sum[side] += gain * lines[side].read (std::max (shortest, latency + delays.at (2 * v + side, chunk.within + n)));
        }

        const float direct = own.next(), crossed = across.next(), dry = original.next();
        chunk.output[0][n] = dry * chunk.dry[0][n] + direct * sum[0] + crossed * sum[1];
        chunk.output[1][n] = dry * chunk.dry[1][n] + direct * sum[1] + crossed * sum[0];
    }
}
}
