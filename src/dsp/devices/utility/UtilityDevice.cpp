#include "UtilityDevice.h"
#include "dsp/core/Denormals.h"

namespace spritz::dsp
{
namespace
{
constexpr std::string_view offOn[] { "Off", "On" };
constexpr std::string_view channelModes[] { "Stereo", "Left", "Right", "Swap", "Mono" };
constexpr float silent = -70.0f;

constexpr ParameterInfo table[]
{
    { "gain", "Gain", silent, 24, 0, Unit::decibels, Scale::linear, {}, "Level. The lowest setting is silence" },
    { "balance", "Balance", -100, 100, 0, Unit::percent, Scale::linear, {}, "Turns down the right channel (negative) or the left" },
    { "width", "Width", 0, 200, 100, Unit::percent, Scale::linear, {}, "0 is mono, 100 leaves the stereo image alone, 200 exaggerates it" },
    { "bassMono", "Bass Mono", 0, 1, 0, Unit::none, Scale::linear, offOn, "Keeps low frequencies in the center" },
    { "bassFreq", "Bass Mono Frequency", 40, 500, 120, Unit::hertz, Scale::logarithmic, {}, "Below this the sound is mono when Bass Mono is on" },
    { "channels", "Channels", 0, 4, 0, Unit::none, Scale::linear, channelModes, "Which input channels are heard, and where" },
    { "invertLeft", "Invert Left", 0, 1, 0, Unit::none, Scale::linear, offOn, "Flips the polarity of the left output" },
    { "invertRight", "Invert Right", 0, 1, 0, Unit::none, Scale::linear, offOn, "Flips the polarity of the right output" }
};

static_assert (std::size (table) == UtilityDevice::numParameters);
}

UtilityDevice::UtilityDevice()
{
    for (std::size_t i = 0; i < numParameters; ++i) values[i] = table[i].defaultValue;
    updateTargets();
}

std::span<const ParameterInfo> UtilityDevice::parameters() const    { return table; }

void UtilityDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    for (auto& m : matrix) m.prepare (sampleRate, 0.02);
    bassAmount.prepare (sampleRate, 0.02);
    bassFrequency.prepare (sampleRate, 0.02);
    reset();
}

void UtilityDevice::reset()
{
    for (auto& m : matrix) m.snap (m.targetValue());
    bassAmount.snap (bassAmount.targetValue());
    bassFrequency.snap (values[bassMonoFrequency]);
    lowCut = Svf::Coefficients::highPass (values[bassMonoFrequency], std::numbers::sqrt2 / 2.0, sampleRate);
    sideFilter.reset();
}

void UtilityDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;
    updateTargets();
}

void UtilityDevice::updateTargets()
{
    // Each output as a mix of the inputs: channel mode, then width, balance, polarity and gain.
    float ll = 1, lr = 0, rl = 0, rr = 1;

    switch ((int) std::lround (values[channels]))
    {
        case 1:  rl = 1; rr = 0; break;
        case 2:  ll = 0; lr = 1; break;
        case 3:  ll = rr = 0; lr = rl = 1; break;
        case 4:  ll = lr = rl = rr = 0.5f; break;
        default: break;
    }

    const float same = 0.5f + values[width] * 0.005f, other = 1.0f - same;
    const float level = values[gain] <= silent ? 0.0f : dbToGain (values[gain]);
    const float side = values[balance] * 0.01f;
    const float left  = level * std::min (1.0f, 1.0f - side) * (values[invertLeft]  > 0.5f ? -1.0f : 1.0f);
    const float right = level * std::min (1.0f, 1.0f + side) * (values[invertRight] > 0.5f ? -1.0f : 1.0f);

    matrix[0].setTarget (left  * (same * ll + other * rl));
    matrix[1].setTarget (left  * (same * lr + other * rr));
    matrix[2].setTarget (right * (same * rl + other * ll));
    matrix[3].setTarget (right * (same * rr + other * lr));

    bassAmount.setTarget (values[bassMono] > 0.5f ? 1.0f : 0.0f);
    bassFrequency.setTarget (values[bassMonoFrequency]);
}

void UtilityDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;

    for (int i = 0; i < block.numSamples; ++i)
    {
        const float inLeft  = isUsable (block.left[i])  ? block.left[i]  : 0.0f;
        const float inRight = isUsable (block.right[i]) ? block.right[i] : 0.0f;
        const float ll = matrix[0].next(), lr = matrix[1].next(), rl = matrix[2].next(), rr = matrix[3].next();
        float left  = ll * inLeft + lr * inRight;
        float right = rl * inLeft + rr * inRight;

        if (bassFrequency.isMoving())
            lowCut = Svf::Coefficients::highPass (bassFrequency.next(), std::numbers::sqrt2 / 2.0, sampleRate);

        // The filter always runs, so switching it on has no start-up transient.
        const float side = 0.5f * (left - right);
        const float removed = bassAmount.next() * (side - (float) sideFilter.process (side, lowCut));
        block.left[i]  = left - removed;
        block.right[i] = right + removed;
    }
}
}
