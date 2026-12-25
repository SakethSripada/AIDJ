#include "TransientDevice.h"

namespace spritz::dsp
{
namespace
{
constexpr MeterInfo meterTable[]
{
    { "gain", "Gain Change", Unit::decibels },
    { "inputLevel", "Input Level", Unit::decibels },
    { "outputLevel", "Output Level", Unit::decibels }
};

constexpr float strength = 0.6f;            // dB of gain for each dB the followers are apart, at 100%
constexpr float mostGainDb = 18.0f;
constexpr double gainSmoothingSeconds = 0.0003;
constexpr float clipSoftness = 0.5f;        // the hardest knee that stays free of aliases at 4x
constexpr int clipSettlingSamples = 256;
}

TransientDevice::TransientDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = Parameters::table[i].defaultValue;

    clipper.setCurve (Curve::clip);
}

std::span<const MeterInfo> TransientDevice::meters() const      { return meterTable; }

float TransientDevice::meterValue (std::size_t index) const
{
    switch (index)
    {
        case gainMeter:     return raised.value() >= lowered.value() ? raised.value() : -lowered.value();
        case inputMeter:    return frame.inputDb();
        case outputMeter:   return frame.outputDb();
        default:            return 0;
    }
}

void TransientDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    lookahead = values[Parameters::lookahead] >= 0.5f ? (int) std::lround (0.001 * sampleRate) : 0;
    clipper.prepare ({ 4, Oversampler::Filter::lowLatency, sampleRate, maxChunk });
    unclipped.prepare (clipper.latencySamples(), maxChunk);
    frame.prepare (sampleRate, latencySamples());
    follower.prepare (sampleRate);
    crossover.prepare (sampleRate, maxChunk);

    for (auto& d : delayed)
        d.prepare (lookahead, maxChunk);

    for (auto* s : { &attack, &sustain })
        s->prepare (sampleRate, 0.02);

    for (auto* s : { &clipShare, &focusShares[0], &focusShares[1], &focusShares[2] })
        s->prepare (sampleRate, 0.01);

    for (auto* m : { &raised, &lowered })
        m->prepare (sampleRate);

    gainSmoothing = (float) onePoleCoefficient (gainSmoothingSeconds, sampleRate);
    reset();
}

void TransientDevice::reset()
{
    applyParameters();
    clipShare.setTarget (values[Parameters::clip]);
    bandWarmUp = hasFocus() ? bandSettlingSamples() : 0;
    chooseFocus();

    for (auto* s : { &attack, &sustain, &clipShare, &focusShares[0], &focusShares[1], &focusShares[2] })
        s->snap (s->targetValue());

    frame.reset();
    follower.reset();
    crossover.reset();
    clipper.reset();
    unclipped.reset();

    for (auto& d : delayed)
        d.reset();

    for (auto* m : { &raised, &lowered })
        m->reset();

    clipWarmUp = values[Parameters::clip] >= 0.5f ? clipSettlingSamples : 0;
    gainDb = 0;
}

void TransientDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;
    applyParameters();
}

void TransientDevice::applyParameters()
{
    using P = Parameters;
    attack.setTarget (values[P::attack] * 0.01f * strength);
    sustain.setTarget (values[P::sustain] * 0.01f * strength);
    follower.setSpeed (values[P::speed]);
    crossover.setFrequencies (std::span (&values[P::split], 1));

    frame.setParameters (values[P::mix], values[P::output], values[P::bypass] >= 0.5f);
}

void TransientDevice::process (Block& block)
{
    frame.process (block, [this] (EffectFrame::Chunk& chunk) { processChunk (chunk); });
}

/** The crossover only runs while a band is in focus. It has to settle before it is heard, so until
    then the whole sound stays in focus. */
void TransientDevice::chooseFocus()
{
    const bool isSettled = bandWarmUp >= bandSettlingSamples();

    for (std::size_t i = 0; i < focusShares.size(); ++i)
        focusShares[i].setTarget ((std::size_t) (isSettled ? values[Parameters::focus] : 0.0f) == i ? 1.0f : 0.0f);
}

void TransientDevice::processChunk (EffectFrame::Chunk& chunk)
{
    chooseFocus();
    const bool usesBands = hasFocus() || focusShares[0].isMoving();

    if (usesBands)
    {
        if (bandWarmUp == 0)
        {
            crossover.reset();
            delayed[1].reset();
            delayed[2].reset();
        }

        crossover.process (chunk.audio[0], chunk.audio[1], chunk.numSamples);
        bandWarmUp = std::min (bandWarmUp + chunk.numSamples, bandSettlingSamples());
    }
    else
    {
        bandWarmUp = 0;
    }

    const float* parts[3][2] { { chunk.audio[0], chunk.audio[1] },
                               { crossover.band (0, 0), crossover.band (0, 1) },
                               { crossover.band (1, 0), crossover.band (1, 1) } };

    for (std::size_t i = 0; i < (usesBands ? 3 : 1); ++i)
        delayed[i].push (parts[i][0], parts[i][1], chunk.numSamples);

    float highest = 0, lowest = 0;

    for (int n = 0; n < chunk.numSamples; ++n)
    {
        const float whole = focusShares[0].next(), low = focusShares[1].next(), high = focusShares[2].next();
        float loudest = 0;

        for (std::size_t c = 0; c < 2; ++c)
            loudest = std::max (loudest, std::abs (whole * parts[0][c][n] + (usesBands ? low * parts[1][c][n] + high * parts[2][c][n] : 0.0f)));

        const auto hit = follower.next (loudest);
        const float wanted = std::clamp (attack.next() * hit.rising + sustain.next() * hit.ringing, -mostGainDb, mostGainDb);
        gainDb += gainSmoothing * (wanted - gainDb);
        gainDb = std::abs (gainDb) < 1.0e-5f ? 0.0f : gainDb;
        highest = std::max (highest, gainDb);
        lowest = std::min (lowest, gainDb);

        const float gain = fastDbToGain (gainDb);
        const float onLows = low * gain + high, onHighs = high * gain + low;

        for (std::size_t c = 0; c < 2; ++c)
        {
            const auto part = [&] (std::size_t i) { return delayed[i].delayed (c)[n]; };
            chunk.audio[c][n] = whole * gain * part (0) + (usesBands ? onLows * part (1) + onHighs * part (2) : 0.0f);
        }
    }

    raised.update (highest, chunk.numSamples);
    lowered.update (-lowest, chunk.numSamples);
    clipPeaks (chunk);
}

void TransientDevice::clipPeaks (EffectFrame::Chunk& chunk)
{
    float* left = chunk.audio[0];
    float* right = chunk.audio[1];
    const int numSamples = chunk.numSamples;
    unclipped.push (left, right, numSamples);

    // The clipper only runs when it is heard, and gets a moment to settle before that.
    const bool isWanted = values[Parameters::clip] >= 0.5f, isHeard = clipShare.isMoving() || clipShare.targetValue() > 0.0f;

    if (isWanted || isHeard)
    {
        Ramp noBias, softness;
        noBias.values.fill (0.0f);
        softness.values.fill (clipSoftness);

        if (clipWarmUp == 0 && ! isHeard)
            clipper.reset();

        clipper.process (left, right, numSamples, { noBias.data(), softness.data(), true });
        clipWarmUp = std::min (clipWarmUp + numSamples, clipSettlingSamples);
        clipShare.setTarget (isWanted && clipWarmUp == clipSettlingSamples ? 1.0f : 0.0f);
    }

    if (! isWanted)
    {
        clipWarmUp = 0;
        clipShare.setTarget (0.0f);
    }

    for (int n = 0; n < numSamples; ++n)
    {
        const float amount = clipShare.next();

        for (std::size_t c = 0; c < 2; ++c)
            chunk.audio[c][n] = amount == 1.0f ? chunk.audio[c][n] : unclipped.delayed (c)[n] + amount * (chunk.audio[c][n] - unclipped.delayed (c)[n]);
    }
}
}
