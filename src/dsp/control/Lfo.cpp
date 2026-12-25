#include "dsp/control/Lfo.h"
#include "dsp/core/Random.h"
#include "dsp/core/Sine.h"

namespace spritz::dsp
{
void Lfo::start (std::uint64_t randomSeed)
{
    *this = {};
    seed = randomSeed;
}

float Lfo::shapeAt (const LfoSettings& settings, double cycles, std::uint64_t seed)
{
    const double whole = std::floor (cycles);
    const double phase = cycles - whole;
    const auto index = (std::uint64_t) (std::int64_t) whole;

    switch (settings.shape)
    {
        case LfoShape::sine:            return (float) sineOfTurns (phase);
        case LfoShape::triangle:        return (float) (phase < 0.25 ? 4.0 * phase : phase < 0.75 ? 2.0 - 4.0 * phase : 4.0 * phase - 4.0);
        case LfoShape::sawUp:           return (float) (2.0 * phase - 1.0);
        case LfoShape::sawDown:         return (float) (1.0 - 2.0 * phase);
        case LfoShape::square:          return phase < 0.5 ? 1.0f : -1.0f;
        case LfoShape::sampleAndHold:   return Random::hash (seed, index);

        case LfoShape::smoothRandom:
        {
            const double x = phase * phase * (3.0 - 2.0 * phase);
            return (float) std::lerp ((double) Random::hash (seed, index), (double) Random::hash (seed, index + 1), x);
        }

        case LfoShape::curve:           return settings.curve != nullptr ? settings.curve->valueAt (phase) : 0.0f;
    }

    return 0;
}

float Lfo::raw (const LfoSettings& settings) const
{
    const bool playsOnce = settings.mode == LfoMode::oneShot || settings.mode == LfoMode::envelope;
    double position = cycles;

    // Stopping just short of the end holds the last value instead of the first.
    if (playsOnce)
        position = std::min (position, 1.0 - 1.0e-9);

    return shapeAt (settings, position + settings.startPhase, settings.mode == LfoMode::free ? 0 : seed);
}

void Lfo::skip (int samples, const LfoSettings& settings)
{
    const bool waits = settings.mode != LfoMode::free;
    const double moving = waits ? std::min ((double) samples, std::max (0.0, age + samples - settings.delay)) : samples;
    age += samples;
    cycles += moving * settings.cyclesPerSample;
}

void Lfo::advance (int samples, const LfoSettings& settings)
{
    skip (samples, settings);

    if (settings.smoothing > 0)
        smoothed += (raw (settings) - smoothed) * (float) -std::expm1 (-samples / settings.smoothing);
    else
        smoothed = raw (settings);
}

void Lfo::settle (const LfoSettings& settings)      { smoothed = raw (settings); }

float Lfo::value (const LfoSettings& settings) const
{
    float y = smoothed;

    if (settings.mode == LfoMode::envelope)
        y = 0.5f + 0.5f * y;

    const double sinceDelay = age - settings.delay;

    if (sinceDelay < 0 || (settings.rise > 0 && sinceDelay < settings.rise))
        y *= (float) (std::max (0.0, sinceDelay) / std::max (1.0, settings.rise));

    return y;
}
}
