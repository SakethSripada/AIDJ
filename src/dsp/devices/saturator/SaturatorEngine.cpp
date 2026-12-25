#include "SaturatorEngine.h"

namespace spritz::dsp
{
namespace
{
using P = SaturatorParameters;

constexpr double tiltHz = 1000;
constexpr float tiltDb = 9;                                 // at a tone of 100%
constexpr float mostBias = 0.6f, tubeBias = 0.3f;           // a tube is asymmetrical to begin with
constexpr float mostDiodeRatio = 4;
constexpr double offsetFilterHz = 5;

// Tape: highs are recorded hot and cut on playback, the head lifts the lows a little, and
// loud passages erase some of their own highs.
constexpr double emphasisHz = 2500, emphasisDb = 6;
constexpr double headBumpHz = 80, headBumpDb = 1.5, headBumpQ = 0.8;
constexpr double tapeLossHz = 7000, mostTapeLoss = 0.6;

Curve shapeOf (P::Curve curve)
{
    switch (curve)
    {
        case P::soft:       return Curve::soft;
        case P::arctan:     return Curve::arctan;
        case P::diode:      return Curve::diode;
        case P::clip:       return Curve::clip;
        case P::fold:       return Curve::fold;
        case P::tanh:
        case P::tube:
        case P::tape:       break;
    }

    return Curve::tanh;
}

float biasOf (P::Curve curve, float amount)
{
    if (curve == P::diode)
        return 0;                       // its bias sets how much harder the negative half is driven

    return curve == P::tube ? tubeBias + (mostBias - tubeBias) * amount : mostBias * amount;
}

float shapeParameterOf (P::Curve curve, float softness, float bias)
{
    return curve == P::diode ? 1.0f + (mostDiodeRatio - 1.0f) * bias : softness;
}
}

void SaturatorEngine::Path::prepare (double rate, int factor, Oversampler::Filter filter)
{
    shaper.prepare ({ factor, filter, rate, maxChunk });
    isPureDelay = factor == 1 || filter == Oversampler::Filter::linearPhase;
    int filterLatency = 0;

    if (! isPureDelay)
    {
        cleanFilter.prepare ({ factor, filter, rate, maxChunk, 0 });
        filterLatency = cleanFilter.latencySamples();
    }

    cleanDelay.prepare (shaper.latencySamples() - filterLatency, maxChunk);
    reset();
}

void SaturatorEngine::Path::reset()
{
    shaper.reset();
    cleanDelay.reset();
    silentSamples = 0;

    if (! isPureDelay)
        cleanFilter.reset();
}

void SaturatorEngine::Path::processClean (float* left, float* right, int numSamples)
{
    // Usually nothing is left clean. Once the filters have run empty there's no work to do.
    const auto isZero = [] (float x) { return x == 0.0f; };
    const bool isSilent = std::all_of (left, left + numSamples, isZero) && std::all_of (right, right + numSamples, isZero);
    silentSamples = isSilent ? std::min (silentSamples + numSamples, 1 << 20) : 0;

    if (silentSamples > 4096)
        return;

    cleanDelay.push (left, right, numSamples);
    std::copy_n (cleanDelay.delayed (0), numSamples, left);
    std::copy_n (cleanDelay.delayed (1), numSamples, right);

    if (! isPureDelay)
    {
        cleanFilter.up (left, right, numSamples);
        cleanFilter.down (left, right, numSamples);
    }
}

void SaturatorEngine::prepare (double newSampleRate, int factor, int finerFactor, Oversampler::Filter filter)
{
    sampleRate = newSampleRate;
    paths[0].prepare (sampleRate, factor, filter);
    paths[1].prepare (sampleRate, finerFactor, filter);
    latency = std::max (paths[0].shaper.latencySamples(), paths[1].shaper.latencySamples());

    for (std::size_t i = 0; i < paths.size(); ++i)
        alignment[i].prepare (latency - paths[i].shaper.latencySamples(), maxChunk);

    for (auto* s : { &drive, &level, &ceiling, &bias, &shape, &tone, &mix })
        s->prepare (sampleRate, 0.02);

    for (auto* s : { &lowHz, &highHz })
        s->prepare (sampleRate, 0.03);

    offsetCoefficient = onePoleCoefficient (1.0 / (twoPi * offsetFilterHz), sampleRate);
    envelopeAttack = onePoleCoefficient (0.0002, sampleRate);
    envelopeRelease = onePoleCoefficient (0.05, sampleRate);

    emphasis = Shelf::Settings::highShelf (emphasisHz, dbToGain ((float) emphasisDb), sampleRate);
    deemphasis = emphasis.invert();
    tiltCenter = std::tan (pi * tiltHz / sampleRate);
    tapeLoss = Shelf::Settings::highShelf (tapeLossHz, 1.0, sampleRate);
    const double bump = std::pow (10.0, headBumpDb / 40.0);
    const auto c = Svf::Coefficients::design (headBumpHz, headBumpQ * bump, sampleRate);
    headBump = c.mix (1.0, c.k * bump * bump, 1.0);
}

void SaturatorEngine::start (const Configuration& newConfig, const Values& values)
{
    config = newConfig;
    setValues (values);

    for (auto* s : { &drive, &level, &ceiling, &bias, &shape, &tone, &mix })
        s->snap (s->targetValue());

    for (auto* s : { &lowHz, &highHz })
        s->snap (s->targetValue());

    lowSplit = LinkwitzRiley::Coefficients::design (lowHz.targetValue(), sampleRate);
    highSplit = LinkwitzRiley::Coefficients::design (highHz.targetValue(), sampleRate);
    envelope = 0;
    channels = {};

    for (auto& path : paths)
    {
        path.reset();
        path.shaper.setCurve (shapeOf (config.curve));
    }

    for (auto& a : alignment)
        a.reset();
}

void SaturatorEngine::setValues (const Values& values)
{
    const float amount = values[P::bias] * 0.01f;
    drive.setTarget (values[P::drive]);
    ceiling.setTarget (values[P::ceiling]);
    bias.setTarget (biasOf (config.curve, amount));
    shape.setTarget (shapeParameterOf (config.curve, values[P::softness] * 0.01f, amount));
    tone.setTarget (values[P::tone] * 0.01f);
    mix.setTarget (values[P::mix] * 0.01f);
    lowHz.setTarget (values[P::lowFrequency]);
    highHz.setTarget (values[P::highFrequency]);
    level.setTarget (values[P::autoGain] >= 0.5f ? levelCompensationDb (values) : 0.0f);
}

/** The gain that brings a sine peaking at -12 dBFS back to its original level. Never positive,
    so that the ceiling holds. */
float SaturatorEngine::levelCompensationDb (const Values& values) const
{
    constexpr int points = 32;
    constexpr float reference = 0.25f;
    const float gain = dbToGain (values[P::drive] - values[P::ceiling]) * reference, offset = bias.targetValue();
    float sum = 0, squares = 0;

    withCurve (shapeOf (config.curve), shape.targetValue(), [&] (const auto& f)
    {
        for (int i = 0; i < points; ++i)
        {
            const float y = f.value (gain * (float) std::sin (twoPi * (i + 0.5) / points) + offset);
            sum += y;
            squares += y * y;
        }
    });

    const float mean = sum / points, power = squares / points - mean * mean;
    const float output = std::sqrt (std::max (power, 1.0e-12f)) * dbToGain (values[P::ceiling]);
    return std::min (0.0f, gainToDb (reference * (float) std::sqrt (0.5) / output));
}

void SaturatorEngine::splitBands (float* const* band, float* const* rest, int numSamples)
{
    for (std::size_t c = 0; c < channels.size(); ++c)
        std::fill_n (rest[c], numSamples, 0.0f);

    if (! config.splitsLows && ! config.splitsHighs)
        return;

    for (int n = 0; n < numSamples; ++n)
    {
        if (lowHz.isMoving())
            lowSplit = LinkwitzRiley::Coefficients::design (lowHz.next(), sampleRate);

        if (highHz.isMoving())
            highSplit = LinkwitzRiley::Coefficients::design (highHz.next(), sampleRate);

        for (std::size_t c = 0; c < channels.size(); ++c)
        {
            auto& channel = channels[c];
            double middle = band[c][n], clean = 0;

            if (config.splitsLows)
            {
                const auto split = channel.lowSplit.process (middle, lowSplit);
                middle = split.high;
                clean = config.splitsHighs ? channel.lowsPhase.allPass (split.low, highSplit) : split.low;
            }

            if (config.splitsHighs)
            {
                const auto split = channel.highSplit.process (middle, highSplit);
                middle = split.low;
                clean += split.high;
            }

            band[c][n] = (float) middle;
            rest[c][n] = (float) clean;
        }
    }
}

// The filters around the curve run at the original rate. They are linear, so nothing they do
// can alias, and doing them here costs a fraction of doing them at the higher one.
void SaturatorEngine::shapeInput (float* const* band, int numSamples)
{
    const bool isTape = config.curve == P::tape;
    isTilted = tone.isMoving() || tone.targetValue() != 0.0f;
    Shelf::Settings tilt;

    if (isTilted)
    {
        tone.fill (tiltRamp.data(), numSamples);

        for (int n = 0; n < numSamples; ++n)
            tiltRamp[(std::size_t) n] = fastDbToGain (tiltDb * tiltRamp[(std::size_t) n]);
    }

    for (int n = 0; n < numSamples; ++n)
    {
        if (isTilted)
            tilt = Shelf::Settings::tilt (tiltCenter, tiltRamp[(std::size_t) n]);

        const float gain = fastDbToGain (drive.next() - ceilingRamp[(std::size_t) n]);
        double loudest = 0;

        for (std::size_t c = 0; c < channels.size(); ++c)
        {
            auto& channel = channels[c];
            double x = band[c][n];

            if (isTilted)
                x = channel.tiltIn.process (x, tilt);

            if (isTape)
                x = channel.emphasisIn.process (x, emphasis);

            band[c][n] = (float) (x * gain);
            loudest = std::max (loudest, (double) std::abs (band[c][n]));
        }

        if (isTape)
        {
            envelope += (loudest > envelope ? envelopeAttack : envelopeRelease) * (loudest - envelope);
            envelopeRamp[(std::size_t) n] = (float) envelope;
        }
    }

    if (! isTilted)
        for (auto& channel : channels)
        {
            channel.tiltIn.reset();
            channel.tiltOut.reset();
        }
}

void SaturatorEngine::shapeOutput (float* const* band, int numSamples)
{
    const bool isTape = config.curve == P::tape;
    Shelf::Settings untilt;
    const auto& asymmetry = config.curve == P::diode ? shapeRamp : biasRamp;
    const float rest = config.curve == P::diode ? 1.0f : 0.0f;

    for (int n = 0; n < numSamples; ++n)
    {
        const auto i = (std::size_t) n;
        const float gain = fastDbToGain (ceilingRamp[i] + level.next());

        // A symmetrical curve makes no offset of its own, so one in the input is left alone.
        const double offsetRemoved = std::min (1.0f, 50.0f * (asymmetry[i] - rest));

        if (isTape)
            tapeLoss.high = 1.0 - mostTapeLoss * envelopeRamp[i] / (1.0 + envelopeRamp[i]);

        if (isTilted)
            untilt = Shelf::Settings::tilt (tiltCenter, tiltRamp[i]).invert();

        for (std::size_t c = 0; c < channels.size(); ++c)
        {
            auto& channel = channels[c];
            double y = band[c][n];
            channel.offset += offsetCoefficient * (y - channel.offset);
            y -= offsetRemoved * channel.offset;

            if (isTape)
            {
                y = channel.emphasisOut.process (y, deemphasis);
                y = channel.tapeLoss.process (y, tapeLoss);
                y = channel.headBump.process (y, headBump);
            }

            if (isTilted)
                y = channel.tiltOut.process (y, untilt);

            band[c][n] = (float) (y * gain);
        }
    }
}

void SaturatorEngine::process (float* left, float* right, int numSamples)
{
    const std::size_t index = config.usesFinerPath ? 1 : 0;
    auto& path = paths[index];
    float* band[] { left, right };

    if (latency > path.shaper.latencySamples())
    {
        alignment[index].push (left, right, numSamples);
        std::copy_n (alignment[index].delayed (0), numSamples, left);
        std::copy_n (alignment[index].delayed (1), numSamples, right);
    }

    Ramp cleanLeft, cleanRight, mixRamp;
    float* clean[] { cleanLeft.data(), cleanRight.data() };
    splitBands (band, clean, numSamples);
    mix.fill (mixRamp.data(), numSamples);

    for (std::size_t c = 0; c < channels.size(); ++c)
        for (int n = 0; n < numSamples; ++n)
            clean[c][n] += (1.0f - mixRamp[(std::size_t) n]) * band[c][n];

    const bool isConstant = ! bias.isMoving() && ! shape.isMoving();
    ceiling.fill (ceilingRamp.data(), numSamples);
    bias.fill (biasRamp.data(), numSamples);
    shape.fill (shapeRamp.data(), numSamples);

    shapeInput (band, numSamples);
    path.shaper.process (left, right, numSamples, { biasRamp.data(), shapeRamp.data(), isConstant });
    shapeOutput (band, numSamples);
    path.processClean (clean[0], clean[1], numSamples);

    for (std::size_t c = 0; c < channels.size(); ++c)
        for (int n = 0; n < numSamples; ++n)
            band[c][n] = band[c][n] * mixRamp[(std::size_t) n] + clean[c][n];
}
}
