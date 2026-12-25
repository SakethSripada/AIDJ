#include "SaturatorDevice.h"
#include "dsp/core/Denormals.h"

namespace spritz::dsp
{
namespace
{
enum Meter { inputMeter, outputMeter };

constexpr MeterInfo meterTable[]
{
    { "inputLevel", "Input Level", Unit::decibels },
    { "outputLevel", "Output Level", Unit::decibels }
};

constexpr int quality4x = 2;

// Below this softness a clip at 4x leaves aliases above -90 dB from a 5 kHz tone driven by 12 dB.
constexpr float softEnoughFor4x = 60.0f;

float peakOf (const float* left, const float* right, int numSamples)
{
    float peak = 0;

    for (int n = 0; n < numSamples; ++n)
        peak = std::max (peak, std::max (std::abs (left[n]), std::abs (right[n])));

    return peak;
}
}

std::unique_ptr<Processor> SaturatorDevice::create()        { return std::make_unique<SaturatorDevice>(); }

SaturatorDevice::SaturatorDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = Parameters::table[i].defaultValue;
}

std::span<const MeterInfo> SaturatorDevice::meters() const      { return meterTable; }

float SaturatorDevice::meterValue (std::size_t index) const
{
    switch (index)
    {
        case inputMeter:    return gainToDb (inputLevel.value());
        case outputMeter:   return gainToDb (outputLevel.value());
        default:            return 0;
    }
}

void SaturatorDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    preparedQuality = (int) values[Parameters::quality];
    const int factor = 1 << preparedQuality;
    const auto filter = values[Parameters::linearPhase] >= 0.5f ? Oversampler::Filter::linearPhase : Oversampler::Filter::lowLatency;

    for (auto& engine : engines)
        engine.prepare (sampleRate, factor, preparedQuality == quality4x ? 2 * factor : factor, filter);

    warmUpLength = latencySamples() + (int) std::lround (0.03 * sampleRate);
    fadeLength = std::max (1, (int) std::lround (0.01 * sampleRate));
    output.prepare (sampleRate, 0.02);
    ceiling.prepare (sampleRate, 0.02);
    bypass.prepare (sampleRate, maxChunk, latencySamples());
    inputLevel.prepare (sampleRate);
    outputLevel.prepare (sampleRate);
    reset();
}

void SaturatorDevice::reset()
{
    applyParameters();
    engines[active].start (wantedConfiguration(), values);
    changePosition = -1;
    output.snap (output.targetValue());
    ceiling.snap (ceiling.targetValue());
    bypass.reset();
    inputLevel.reset();
    outputLevel.reset();
}

void SaturatorDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;
    applyParameters();
}

void SaturatorDevice::applyParameters()
{
    for (auto& engine : engines)
        engine.setValues (values);

    output.setTarget (dbToGain (values[Parameters::output]));
    ceiling.setTarget (dbToGain (values[Parameters::ceiling]));
    bypass.setBypassed (values[Parameters::bypass] >= 0.5f);
}

SaturatorEngine::Configuration SaturatorDevice::wantedConfiguration() const
{
    using P = Parameters;
    const auto curve = (P::Curve) (int) values[P::curve];
    const bool hasCorner = curve == P::diode || (curve == P::clip && values[P::softness] < softEnoughFor4x);

    return { curve, hasCorner && preparedQuality == quality4x,
             values[P::lowFrequency] > P::lowFrequencyOff, values[P::highFrequency] < P::highFrequencyOff };
}

void SaturatorDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;

    for (int start = 0; start < block.numSamples;)
    {
        int count = std::min (maxChunk, block.numSamples - start);

        if (changePosition < 0)
        {
            if (const auto wanted = wantedConfiguration(); wanted != engines[active].configuration())
            {
                engines[1 - active].start (wanted, values);
                changePosition = 0;
            }
        }

        if (changePosition >= 0)
            count = std::min (count, warmUpLength + fadeLength - changePosition);

        processChunk (block.left + start, block.right + start, count);
        start += count;
    }
}

void SaturatorDevice::processChunk (float* left, float* right, int numSamples)
{
    for (auto* channel : { left, right })
        for (int n = 0; n < numSamples; ++n)
            channel[n] = isUsable (channel[n]) ? channel[n] : 0.0f;

    inputLevel.update (peakOf (left, right, numSamples), numSamples);
    bypass.capture (left, right, numSamples);

    if (changePosition >= 0)
    {
        std::array<float, maxChunk> nextLeft, nextRight;
        std::copy_n (left, numSamples, nextLeft.data());
        std::copy_n (right, numSamples, nextRight.data());
        engines[active].process (left, right, numSamples);
        engines[1 - active].process (nextLeft.data(), nextRight.data(), numSamples);

        for (int n = 0; n < numSamples; ++n)
        {
            const auto i = (std::size_t) n;
            const float amount = std::max (0.0f, (float) (changePosition + n + 1 - warmUpLength) / (float) fadeLength);
            left[n] += amount * (nextLeft[i] - left[n]);
            right[n] += amount * (nextRight[i] - right[n]);
        }

        changePosition += numSamples;

        if (changePosition == warmUpLength + fadeLength)
        {
            active = 1 - active;
            changePosition = -1;
        }
    }
    else
    {
        engines[active].process (left, right, numSamples);
    }

    finishChunk (left, right, numSamples);
    outputLevel.update (peakOf (left, right, numSamples), numSamples);
    bypass.apply (left, right, numSamples);
}

void SaturatorDevice::finishChunk (float* left, float* right, int numSamples)
{
    const bool isStrict = values[Parameters::strictCeiling] >= 0.5f;

    for (int n = 0; n < numSamples; ++n)
    {
        const float gain = output.next(), limit = isStrict ? ceiling.next() : 1.0e9f;
        left[n] = std::clamp (left[n] * gain, -limit, limit);
        right[n] = std::clamp (right[n] * gain, -limit, limit);
    }

    if (! isStrict)
        ceiling.snap (ceiling.targetValue());
}
}
