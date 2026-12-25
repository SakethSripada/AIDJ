#include "LimiterDevice.h"
#include "dsp/core/Denormals.h"

namespace spritz::dsp
{
namespace
{
enum Meter { gainReductionMeter, truePeakMeter, momentaryMeter, shortTermMeter, integratedMeter, rangeMeter };

constexpr MeterInfo meterTable[]
{
    { "gainReduction", "Gain Reduction", Unit::decibels },
    { "truePeak", "True Peak", Unit::decibels },
    { "momentary", "Momentary Loudness (LUFS)", Unit::decibels },
    { "shortTerm", "Short-Term Loudness (LUFS)", Unit::decibels },
    { "integrated", "Integrated Loudness (LUFS)", Unit::decibels },
    { "loudnessRange", "Loudness Range (LU)", Unit::decibels }
};

constexpr double rampSeconds = 0.02;
constexpr int clipOversampling = 4;
constexpr float clipSoftness = 0.5f;        // the hardest knee that stays free of aliases at 4x
constexpr float clipHeadroomDb = 12.0f;     // how far above the ceiling the clipper starts out
constexpr int clipSettlingSamples = 256;
}

std::unique_ptr<Processor> LimiterDevice::create()      { return std::make_unique<LimiterDevice>(); }

LimiterDevice::LimiterDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = Parameters::table[i].defaultValue;
}

std::span<const MeterInfo> LimiterDevice::meters() const    { return meterTable; }

float LimiterDevice::meterValue (std::size_t index) const
{
    switch (index)
    {
        case gainReductionMeter:    return reduction.value();
        case truePeakMeter:         return gainToDb (truePeak.value());
        case momentaryMeter:        return outputLoudness.momentary();
        case shortTermMeter:        return outputLoudness.shortTerm();
        case integratedMeter:       return outputLoudness.integrated();
        case rangeMeter:            return outputLoudness.range();
        default:                    return 0;
    }
}

int LimiterDevice::latencySamples() const   { return clipper.latencySamples() + limiter.latencySamples(); }

void LimiterDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;

    for (auto* s : { &gain, &ceiling, &link, &clipCeiling })
        s->prepare (sampleRate, rampSeconds);

    clipFade.prepare (sampleRate, 0.01);
    matchGain.prepare (sampleRate, 0.2);

    clipper.prepare ({ clipOversampling, Oversampler::Filter::lowLatency, sampleRate, maxChunk });
    clipper.setCurve (Curve::clip);
    clipDry.prepare (clipper.latencySamples(), maxChunk);
    limiter.prepare (sampleRate, values[Parameters::lookahead] * 0.001);
    bypass.prepare (sampleRate, maxChunk, latencySamples());

    truePeak.prepare (sampleRate);
    reduction.prepare (sampleRate);
    inputLoudness.prepare (sampleRate);
    outputLoudness.prepare (sampleRate);
    reset();
}

void LimiterDevice::reset()
{
    applyParameters();

    for (auto* s : { &gain, &ceiling, &link, &clipCeiling })
        s->snap (s->targetValue());

    clipFade.snap (values[Parameters::clipAmount] > 0.0f ? 1.0f : 0.0f);
    clipWarmUp = 0;
    matchGain.snap (1.0f);

    clipper.reset();
    clipDry.reset();
    limiter.reset();
    bypass.reset();
    truePeak.reset();
    reduction.reset();
    inputLoudness.reset();
    outputLoudness.reset();
    wasPlaying = false;
}

void LimiterDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;
    applyParameters();
}

void LimiterDevice::applyParameters()
{
    using P = Parameters;
    const float amount = values[P::clipAmount] * 0.01f;
    gain.setTarget (dbToGain (values[P::gain]));
    ceiling.setTarget (dbToGain (values[P::ceiling]));
    link.setTarget (values[P::link] * 0.01f);
    clipCeiling.setTarget (dbToGain (values[P::ceiling] + clipHeadroomDb * (1.0f - amount)));
    bypass.setBypassed (values[P::bypass] >= 0.5f);

    limiter.setSettings ({ values[P::release] * 0.001, values[P::autoRelease] >= 0.5f, values[P::truePeak] >= 0.5f });
}

void LimiterDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;

    if (block.transport.isPlaying && ! wasPlaying)
        outputLoudness.restartIntegration();

    wasPlaying = block.transport.isPlaying;

    for (int start = 0; start < block.numSamples;)
    {
        // Chunks also end where the loudness meters update and where the clipper has settled,
        // so what happens there doesn't depend on the block size.
        int count = std::min ({ block.numSamples - start, maxChunk, inputLoudness.samplesUntilUpdate() });

        if (clipWarmUp > 0)
            count = std::min (count, clipWarmUp);

        processChunk (block.left + start, block.right + start, count);
        start += count;
    }
}

void LimiterDevice::processChunk (float* left, float* right, int numSamples)
{
    for (auto* channel : { left, right })
        for (int n = 0; n < numSamples; ++n)
            channel[n] = isUsable (channel[n]) ? channel[n] : 0.0f;

    bypass.capture (left, right, numSamples);
    inputLoudness.process (left, right, numSamples);

    Ramp ramp, linkRamp;
    gain.fill (ramp.data(), numSamples);

    for (int n = 0; n < numSamples; ++n)
    {
        left[n] *= ramp[(std::size_t) n];
        right[n] *= ramp[(std::size_t) n];
    }

    clip (left, right, numSamples);

    ceiling.fill (ramp.data(), numSamples);
    link.fill (linkRamp.data(), numSamples);
    const float smallestGain = limiter.process (left, right, numSamples, ramp.data(), linkRamp.data());

    reduction.update (-gainToDb (smallestGain), numSamples);
    truePeak.process (left, right, numSamples);
    const bool isLoudnessUpdated = outputLoudness.process (left, right, numSamples);
    matchLoudness (left, right, numSamples, isLoudnessUpdated);
    bypass.apply (left, right, numSamples);
}

void LimiterDevice::clip (float* left, float* right, int numSamples)
{
    clipDry.push (left, right, numSamples);
    Ramp level;
    clipCeiling.fill (level.data(), numSamples);

    const bool isWanted = values[Parameters::clipAmount] > 0.0f;
    const bool isIdle = ! clipFade.isMoving() && clipFade.targetValue() == 0.0f;

    if (isWanted && isIdle && clipWarmUp == 0)
    {
        clipper.reset();
        clipWarmUp = clipSettlingSamples;
    }

    if (! isWanted)
    {
        clipFade.setTarget (0.0f);
        clipWarmUp = 0;
    }

    if (! isWanted && isIdle)
    {
        std::copy_n (clipDry.delayed (0), numSamples, left);
        std::copy_n (clipDry.delayed (1), numSamples, right);
        return;
    }

    Ramp noBias, softness;
    noBias.fill (0.0f);
    softness.fill (clipSoftness);

    for (int n = 0; n < numSamples; ++n)
    {
        left[n] /= level[(std::size_t) n];
        right[n] /= level[(std::size_t) n];
    }

    clipper.process (left, right, numSamples, { noBias.data(), softness.data(), true });

    for (int n = 0; n < numSamples; ++n)
    {
        const float fade = clipFade.next();
        const float dryLeft = clipDry.delayed (0)[n], dryRight = clipDry.delayed (1)[n];
        left[n] = dryLeft + fade * (left[n] * level[(std::size_t) n] - dryLeft);
        right[n] = dryRight + fade * (right[n] * level[(std::size_t) n] - dryRight);
    }

    if (clipWarmUp > 0 && (clipWarmUp -= std::min (clipWarmUp, numSamples)) == 0)
        clipFade.setTarget (1.0f);
}

void LimiterDevice::matchLoudness (float* left, float* right, int numSamples, bool isUpdated)
{
    const bool isOn = values[Parameters::matchLoudness] >= 0.5f;

    if (! isOn)
        matchGain.setTarget (1.0f);

    if (matchGain.isMoving() || matchGain.targetValue() != 1.0f)
        for (int n = 0; n < numSamples; ++n)
        {
            const float g = matchGain.next();
            left[n] *= g;
            right[n] *= g;
        }

    // A new measurement belongs to the end of the chunk, so it applies from the next one.
    // It only ever turns down, because raising the level could push peaks over the ceiling.
    const float in = inputLoudness.shortTerm(), out = outputLoudness.shortTerm();

    if (isOn && isUpdated && std::min (in, out) > -70.0f)
        matchGain.setTarget (std::min (1.0f, dbToGain (in - out)));
}
}
