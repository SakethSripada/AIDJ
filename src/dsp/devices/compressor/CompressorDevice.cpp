#include "CompressorDevice.h"
#include "dsp/core/Denormals.h"
#include "dsp/core/FastMath.h"
#include "dsp/dynamics/GainComputer.h"

namespace spritz::dsp
{
namespace
{
enum Meter { gainReductionMeter, inputMeter, outputMeter };

constexpr MeterInfo meterTable[]
{
    { "gainReduction", "Gain Reduction", Unit::decibels },
    { "inputLevel", "Input Level", Unit::decibels },
    { "outputLevel", "Output Level", Unit::decibels }
};

float peakOf (const float* left, const float* right, int numSamples)
{
    float peak = 0;

    for (int n = 0; n < numSamples; ++n)
        peak = std::max (peak, std::max (std::abs (left[n]), std::abs (right[n])));

    return peak;
}
}

std::unique_ptr<Processor> CompressorDevice::create()       { return std::make_unique<CompressorDevice>(); }

CompressorDevice::CompressorDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = Parameters::table[i].defaultValue;
}

std::span<const MeterInfo> CompressorDevice::meters() const     { return meterTable; }

float CompressorDevice::meterValue (std::size_t index) const
{
    switch (index)
    {
        case gainReductionMeter:    return reduction.value();
        case inputMeter:            return gainToDb (inputLevel.value());
        case outputMeter:           return gainToDb (outputLevel.value());
        default:                    return 0;
    }
}

void CompressorDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    latency = (int) std::lround (Parameters::lookaheadSeconds[(std::size_t) values[Parameters::lookahead]] * sampleRate);

    for (auto* s : smooth.all())
        s->prepare (sampleRate, 0.02);

    smooth.listen.prepare (sampleRate, 0.01);
    filter.prepare (sampleRate);
    dynamics.prepare (sampleRate, latency);
    bypass.prepare (sampleRate, maxChunk, latency);
    listenDelay.prepare (latency, maxChunk);

    for (auto* m : { &reduction, &inputLevel, &outputLevel })
        m->prepare (sampleRate);

    reset();
}

void CompressorDevice::reset()
{
    applyParameters();

    for (auto* s : smooth.all())
        s->snap (s->targetValue());

    filter.reset();
    dynamics.reset();
    bypass.reset();
    listenDelay.reset();

    for (auto* m : { &reduction, &inputLevel, &outputLevel })
        m->reset();
}

void CompressorDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;
    applyParameters();
}

void CompressorDevice::applyParameters()
{
    using P = Parameters;
    const auto isOn = [this] (P::Index i) { return values[i] >= 0.5f; };
    const auto style = (P::Style) (int) values[P::style];
    const float slope = values[P::ratio] >= P::infiniteRatio ? 1.0f : reductionSlope (values[P::ratio]);

    DynamicsCore::Settings settings;
    settings.above = { values[P::threshold], slope, values[P::knee], values[P::range] };
    settings.timing.attackSeconds = values[P::attack] * 0.001;
    settings.timing.releaseSeconds = values[P::release] * 0.001;
    settings.timing.shape = style == P::punch ? Ballistics::Attack::late : Ballistics::Attack::exponential;
    settings.timing.isReleaseAutomatic = isOn (P::autoRelease);
    settings.timing.doesReleaseGrow = style == P::opto;
    settings.timing.isFeedback = style == P::glue;
    settings.holdSeconds = values[P::hold] * 0.001;
    settings.rmsShare = style == P::glue ? 1.0f : (style == P::punch ? 0.0f : values[P::detector] * 0.01f);
    settings.rmsSeconds = values[P::rmsTime] * 0.001;
    settings.stereoLink = values[P::stereoLink] * 0.01f;
    dynamics.setSettings (settings);

    smooth.mix.setTarget (values[P::mix] * 0.01f);
    smooth.output.setTarget (dbToGain (values[P::output]));
    smooth.listen.setTarget (isOn (P::sidechainListen) ? 1.0f : 0.0f);

    const float atFullScale = std::min (slope * amountOver (0.0f, values[P::threshold], values[P::knee]), values[P::range]);
    const float automatic = isOn (P::autoMakeup) ? 0.5f * std::max (atFullScale, -DynamicsCore::mostBoostDb) : 0.0f;
    smooth.makeup.setTarget (values[P::makeup] + automatic);

    filter.setSettings ({ values[P::sidechainHighPass], values[P::sidechainLowPass], values[P::sidechainBellFrequency],
                          values[P::sidechainBellGain], values[P::sidechainBellQ] });
    bypass.setBypassed (isOn (P::bypass));
}

void CompressorDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;
    mostReduction = 0;

    for (int start = 0; start < block.numSamples; start += maxChunk)
    {
        float* audio[] { block.left + start, block.right + start };
        const float* sidechain[] { nullptr, nullptr };

        if (block.sidechainLeft != nullptr && block.sidechainRight != nullptr)
        {
            sidechain[0] = block.sidechainLeft + start;
            sidechain[1] = block.sidechainRight + start;
        }

        processChunk (audio, sidechain, std::min (maxChunk, block.numSamples - start));
    }

    reduction.update (mostReduction, block.numSamples);
}

void CompressorDevice::processChunk (float* const* audio, const float* const* sidechain, int numSamples)
{
    Ramp detected[2], reductionDb[2];
    float* detectedChannels[] { detected[0].data(), detected[1].data() };
    float* reductionChannels[] { reductionDb[0].data(), reductionDb[1].data() };

    for (std::size_t c = 0; c < 2; ++c)
    {
        for (int n = 0; n < numSamples; ++n)
            audio[c][n] = isUsable (audio[c][n]) ? audio[c][n] : 0.0f;

        for (int n = 0; n < numSamples; ++n)
        {
            const float x = sidechain[c] != nullptr ? sidechain[c][n] : audio[c][n];
            detected[c][n] = isUsable (x) ? x : 0.0f;
        }
    }

    inputLevel.update (peakOf (audio[0], audio[1], numSamples), numSamples);
    bypass.capture (audio[0], audio[1], numSamples);
    filter.process (detectedChannels, numSamples);
    listenDelay.push (detectedChannels[0], detectedChannels[1], numSamples);

    mostReduction = std::max (mostReduction, dynamics.process (detectedChannels, reductionChannels, numSamples));

    Ramp makeup, mix, output;
    smooth.makeup.fill (makeup.data(), numSamples);
    smooth.mix.fill (mix.data(), numSamples);
    smooth.output.fill (output.data(), numSamples);

    for (std::size_t c = 0; c < 2; ++c)
    {
        const float* dry = bypass.dry (c);

        for (int n = 0; n < numSamples; ++n)
            audio[c][n] = output[n] * dry[n] * (1.0f + mix[n] * (fastDbToGain (makeup[n] - reductionDb[c][n]) - 1.0f));
    }

    if (smooth.listen.isMoving() || smooth.listen.targetValue() > 0.0f)
        for (int n = 0; n < numSamples; ++n)
        {
            const float amount = smooth.listen.next();

            for (std::size_t c = 0; c < 2; ++c)
                audio[c][n] += amount * (listenDelay.delayed (c)[n] - audio[c][n]);
        }

    outputLevel.update (peakOf (audio[0], audio[1], numSamples), numSamples);
    bypass.apply (audio[0], audio[1], numSamples);
}
}
