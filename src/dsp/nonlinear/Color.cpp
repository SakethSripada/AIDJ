#include "Color.h"

namespace spritz::dsp
{
namespace
{
constexpr float tubeBias = 0.35f, diodeRatio = 1.25f;
constexpr double brightFromHz = 2500;
const float referencePeak = dbToGain (-18.0f);
constexpr int settlingTime = 64;                        // samples until fresh filters have caught up with the sound

Curve curveOf (Color::Type type)
{
    return type == Color::Type::diode ? Curve::diode : Curve::tanh;
}

float biasOf (Color::Type type)
{
    return type == Color::Type::tube ? tubeBias : 0.0f;
}

/** How much of a sine at -18 dBFS is left at its own frequency by a curve driven this hard. */
template <typename Function>
float gainOfReferenceTone (float gain, const Function& curve)
{
    constexpr int points = 32;
    double sum = 0;

    for (int i = 0; i < points; ++i)
    {
        const double sine = std::sin (twoPi * (i + 0.5) / points);
        sum += sine * curve (gain * referencePeak * (float) sine);
    }

    return (float) (2.0 * sum / points) / referencePeak;
}

float gainOfReferenceTone (Color::Type type, float gain)
{
    if (type == Color::Type::iron)
        return gain;                                    // the core makes up for its own losses

    if (type == Color::Type::bright)
        return gainOfReferenceTone (gain, [] (float x) { return x / std::sqrt (1.0f + x * x); });

    return withCurve (curveOf (type), diodeRatio, [&] (const auto& f)
    {
        return gainOfReferenceTone (gain, [&] (float x) { return f.value (biasOf (type) + x); });
    });
}
}

void Color::prepare (const Options& options)
{
    const auto quality = Oversampler::Filter::lowLatency;
    shaper.prepare ({ options.factor, quality, options.sampleRate, maxChunk });
    oversampler.prepare ({ options.factor, quality, options.sampleRate, maxChunk, options.factor > 1 ? (int) innerDelay.size() : 0 });
    iron.prepare (options.sampleRate * options.factor);
    highPassShape = StereoSection::Coefficients::fromSvf (std::tan (pi * brightFromHz / (options.sampleRate * options.factor)), std::sqrt (2.0), 1, 0, 0);

    for (auto* s : { &gain, &makeup })
        s->prepare (options.sampleRate, 0.02);

    amount.prepare (options.sampleRate, 0.005);
    dry.prepare (latencySamples(), maxChunk);

    for (auto& b : blockers)
        b.prepare (options.sampleRate);

    reset();
}

void Color::reset()
{
    dry.reset();
    adoptType();
    amount.snap (type == Type::off ? 0.0f : 1.0f);
    samplesToSettle = 0;
}

/** Starts the wanted type with no memory of the one before. */
void Color::adoptType()
{
    type = wanted;
    shaper.setCurve (curveOf (type));
    shaper.reset();
    oversampler.reset();
    iron.reset();
    innerDelay = {};
    innerPosition = 0;
    highPass.reset();
    saturator.reset();
    lastHigh = {};

    for (auto& b : blockers)
        b.reset();

    samplesToSettle = settlingTime;
    updateGains();
    gain.snap (gain.targetValue());
    makeup.snap (makeup.targetValue());
}

void Color::setDriveDb (float db)
{
    db = std::clamp (db, lowestDriveDb, highestDriveDb);

    if (db == driveDb)
        return;

    driveDb = db;
    updateGains();
}

void Color::updateGains()
{
    const float drive = dbToGain (driveDb);
    gain.setTarget (drive);
    makeup.setTarget (1.0f / gainOfReferenceTone (type, drive));
}

void Color::process (float* left, float* right, int numSamples)
{
    for (int start = 0; start < numSamples; start += maxChunk)
    {
        float* audio[] { left + start, right + start };
        processChunk (audio, std::min (maxChunk, numSamples - start));
    }
}

void Color::processChunk (float* const* audio, int numSamples)
{
    dry.push (audio[0], audio[1], numSamples);

    if (type != wanted && ! amount.isMoving() && amount.targetValue() == 0.0f)
        adoptType();

    amount.setTarget (type == wanted && type != Type::off && samplesToSettle <= 0 ? 1.0f : 0.0f);
    samplesToSettle = std::max (0, samplesToSettle - numSamples);

    if (type == Type::off)
    {
        for (std::size_t c = 0; c < 2; ++c)
            std::copy_n (dry.delayed (c), numSamples, audio[c]);

        return;
    }

    shape (audio, numSamples);

    Ramp amounts;
    amount.fill (amounts.data(), numSamples);

    // Only the difference goes through the blocker, so the sound itself isn't turned in phase.
    for (std::size_t c = 0; c < 2; ++c)
        for (int n = 0; n < numSamples; ++n)
        {
            const double added = blockers[c].process ((double) audio[c][n] - dry.delayed (c)[n]);
            audio[c][n] = (float) (dry.delayed (c)[n] + amounts[(std::size_t) n] * added);
        }
}

void Color::shape (float* const* audio, int numSamples)
{
    Ramp gains, makeups;
    gain.fill (gains.data(), numSamples);
    makeup.fill (makeups.data(), numSamples);

    if (type == Type::iron || type == Type::bright)
    {
        shapeOversampled (audio, gains, makeups, numSamples);
        return;
    }

    for (std::size_t c = 0; c < 2; ++c)
        for (int n = 0; n < numSamples; ++n)
            audio[c][n] *= gains[(std::size_t) n];

    const float bias = biasOf (type), ratio = diodeRatio;
    shaper.process (audio[0], audio[1], numSamples, { &bias, &ratio, true });

    for (std::size_t c = 0; c < 2; ++c)
        for (int n = 0; n < numSamples; ++n)
            audio[c][n] *= makeups[(std::size_t) n];
}

void Color::shapeOversampled (float* const* audio, const Ramp& gains, const Ramp& makeups, int numSamples)
{
    const auto high = oversampler.up (audio[0], audio[1], numSamples);
    const int factor = oversampler.factor();

    for (int n = 0; n < high.numSamples; ++n)
    {
        const Double2 x (high.left[n], high.right[n]);
        const double drive = gains[(std::size_t) (n / factor)], level = makeups[(std::size_t) (n / factor)];
        Double2 y = type == Type::iron ? iron.keepLevel (iron.process (x * drive), drive, referencePeak) * level : brighten (x, drive, level);

        if (factor > 1)
        {
            std::swap (y, innerDelay[innerPosition]);
            innerPosition = (innerPosition + 1) % innerDelay.size();
        }

        high.left[n] = (float) y.first();
        high.right[n] = (float) y.second();
    }

    oversampler.down (audio[0], audio[1], numSamples);
}

/** Swaps the highs for saturated ones. The saturator averages neighboring samples, so what it
    replaces is averaged too, or the two would differ in phase. */
Double2 Color::brighten (Double2 x, double drive, double level)
{
    const Double2 highs = highPass.process (x, highPassShape);
    const Double2 replaced = (highs + lastHigh) * 0.5;
    lastHigh = highs;
    return x + saturator.process (highs * drive) * level - replaced;
}
}
