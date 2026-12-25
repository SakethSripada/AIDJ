#include "Rotary.h"

namespace spritz::dsp::modulation
{
namespace
{
constexpr double speedOfSound = 343.0, splitHz = 800.0, shadeHz = 2500.0;

struct RotorShape
{
    double radius;                                          // meters
    std::array<double, 3> rpm;                              // slow, fast, brake
    double settling;                                        // seconds to cover 63 % of a change of speed
    double direction;
    double behind;                                          // level of what points away from the microphone
    double shadow;                                          // the same for its treble
    std::size_t numPaths;                                   // the walls matter little to the lows
};

constexpr RotorShape shapes[]
{
    { 0.19, { 48.0, 400.0, 0.0 }, 0.45, 1.0, 0.45, 0.35, 3 },
    { 0.15, { 40.0, 340.0, 0.0 }, 1.8, -1.0, 0.7, 1.0, 1 }
};

struct Path { double seconds, turns, level; };
constexpr Path paths[2][3]                                  // for each microphone
{
    { { 0.0, 0.0, 1.0 }, { 0.0031, 0.37, 0.28 }, { 0.0067, 0.71, 0.2 } },
    { { 0.0, 0.0, 1.0 }, { 0.0043, 0.61, 0.28 }, { 0.0059, 0.19, 0.2 } }
};
}

void Rotary::prepare (double newSampleRate, int newLatency)
{
    sampleRate = newSampleRate;
    latency = newLatency;

    for (auto& r : rotors)
    {
        r.line.prepare ((int) (0.01 * sampleRate) + latency);
        r.facing.prepare (sampleRate, 0.05);
    }

    splitShape = LinkwitzRiley::Coefficients::design (splitHz, sampleRate);
    darkening = std::tan (pi * shadeHz / sampleRate);
    blocker.prepare (sampleRate);
    push.prepare (sampleRate, 0.03);
    width.prepare (sampleRate, 0.05);
    filter.prepare (sampleRate);
}

void Rotary::reset (const Values& values)
{
    for (std::size_t i = 0; i < rotors.size(); ++i)
    {
        auto& r = rotors[i];
        r.turns = 0;
        r.speed = shapes[i].rpm[(std::size_t) values[speed]] / 60.0;
        r.line.reset();
        r.facing.reset();
        for (auto& s : r.shade) s.reset();
    }

    tube.reset();
    blocker.reset();
    split.reset();
    push.snap (values[drive] * 0.01f);
    setDrive (push.targetValue());
    filter.setHighCut (values[highCut], values[highCut] < highCutOff);
    filter.reset();
    isFresh = true;
}

void Rotary::setDrive (float amount)
{
    // Drive keeps full scale where it is. This keeps the level of music instead.
    constexpr double usual = 0.18;
    gain = 0.05 + 5.0 * amount * amount;
    makeup = usual * std::tanh (gain) / std::tanh (gain * usual);
}

void Rotary::beginTick (const Values& values)
{
    push.setTarget (values[drive] * 0.01f);
    filter.setHighCut (values[highCut], values[highCut] < highCutOff);
    if (std::exchange (isFresh, false)) width.snap (values[spread] * 0.01);

    // The microphones stand up to half a turn apart.
    const double apart = 0.5 * width.next (values[spread] * 0.01), seconds = tickLength / sampleRate;

    for (std::size_t i = 0; i < rotors.size(); ++i)
    {
        auto& r = rotors[i];
        const auto& s = shapes[i];
        r.speed += (s.rpm[(std::size_t) values[speed]] / 60.0 - r.speed) * -std::expm1 (-seconds / s.settling);
        r.turns += s.direction * r.speed * seconds;
        r.turns -= std::floor (r.turns);

        std::array<double, 2 * numPaths> next {};
        for (std::size_t side = 0; side < 2; ++side)
            for (std::size_t p = 0; p < s.numPaths; ++p)
                next[side * numPaths + p] = sineOfTurns (r.turns + 0.25 - apart * ((double) side - 0.5) + paths[side][p].turns);

        r.facing.aim (next);
    }
}

void Rotary::process (const Chunk& chunk, const Values& values)
{
    if (chunk.within == 0)
        beginTick (values);

    for (int n = 0; n < chunk.numSamples; ++n)
    {
        // One amplifier feeds both, so the sound becomes mono before it is spread again.
        const bool isMoving = push.isMoving();
        const float driven = push.next();
        if (isMoving) setDrive (driven);
        const double mono = 0.5 * (chunk.ahead[0][n] + chunk.ahead[1][n]);
        const double loud = blocker.process (makeup * tube.process (mono, gain, Drive::Curve::tube));
        const auto bands = split.process (loud, splitShape);
        rotors[0].line.push ((float) bands.high);
        rotors[1].line.push ((float) bands.low);

        std::array<float, 2> sum {};

        for (std::size_t i = 0; i < rotors.size(); ++i)
        {
            auto& r = rotors[i];
            const auto& s = shapes[i];
            const double reach = s.radius / speedOfSound * sampleRate;

            for (std::size_t side = 0; side < 2; ++side)
            {
                double direct = 0, around = 0;

                for (std::size_t p = 0; p < s.numPaths; ++p)
                {
                    const double facing = r.facing.at (side * numPaths + p, chunk.within + n);
                    const double late = latency + reach * (1.0 - facing) + paths[side][p].seconds * sampleRate;
                    const double level = std::lerp (s.behind, 1.0, 0.5 + 0.5 * facing) * paths[side][p].level;
                    const double heard = level * r.line.read (late);

                    if (p == 0)
                    {
                        const double treble = std::lerp (s.shadow, 1.0, 0.5 + 0.5 * facing);
                        direct = r.shade[side].process (heard, Shelf::Settings::make (1.0, treble, darkening));
                    }
                    else around += heard;
                }

                sum[side] += (float) (direct + around);
            }
        }

        filter.process (sum[0], sum[1]);
        chunk.output[0][n] = sum[0];
        chunk.output[1][n] = sum[1];
    }
}
}
