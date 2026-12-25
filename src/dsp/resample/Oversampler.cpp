#include "Oversampler.h"
#include <algorithm>
#include <bit>
#include <cassert>
#include <cmath>

namespace spritz::dsp
{
namespace
{
constexpr double firAttenuationDb = 112.0, iirAttenuationDb = 95.0;
}

void Oversampler::prepare (const Options& newOptions)
{
    options = newOptions;
    assert (std::has_single_bit ((unsigned) options.factor) && options.factor <= 16);

    // 20 kHz has to survive at 44.1 kHz, which takes a steeper filter than at higher rates.
    const double passband = std::max (20000.0 / 48000.0, std::min (20000.0 / options.sampleRate, 0.4536));
    const int numLevels = std::countr_zero ((unsigned) options.factor);
    levels.resize ((std::size_t) numLevels);
    double delay = options.innerDelay;                  // in samples at the highest rate

    for (int i = 0; i < numLevels; ++i)
    {
        auto& level = levels[(std::size_t) i];
        const double edge = passband / (2 << i);
        const int maxInput = options.maxBlockSize << i;
        const double ratio = options.factor >> i;       // from this stage's lower rate to the highest

        if (options.filter == Filter::linearPhase)
        {
            level.fir.prepare (edge, firAttenuationDb, maxInput);
            delay += level.fir.delay() * ratio;
        }
        else
        {
            level.iir.prepare (edge, iirAttenuationDb);
            delay += level.iir.delay() * ratio;
        }

        for (auto& channel : level.samples)
            channel.assign ((std::size_t) maxInput * 2, 0.0f);
    }

    for (auto& channel : unprocessed)
        channel.assign (numLevels == 0 ? (std::size_t) options.maxBlockSize : 0, 0.0f);

    latency = (int) std::ceil (delay / options.factor - 1.0e-9);
    double missing = std::max (0.0, latency * options.factor - delay);

    // The fractional part is a first-order all-pass, which is only accurate from half a sample up.
    if (missing > 1.0e-6 && missing < 0.5)
    {
        ++latency;
        missing += options.factor;
    }

    padding.prepare (missing);
}

void Oversampler::reset()
{
    for (auto& level : levels)
    {
        level.fir.reset();
        level.iir.reset();
    }

    padding.reset();
}

Oversampler::Buffer Oversampler::up (const float* left, const float* right, int numSamples)
{
    if (levels.empty())
    {
        std::copy_n (left, numSamples, unprocessed[0].data());
        std::copy_n (right, numSamples, unprocessed[1].data());
        return { unprocessed[0].data(), unprocessed[1].data(), numSamples };
    }

    const float* source[] { left, right };

    for (auto& level : levels)
    {
        float* destination[] { level.samples[0].data(), level.samples[1].data() };

        if (options.filter == Filter::linearPhase)
            level.fir.up (source, destination, numSamples);
        else
            level.iir.up (source, destination, numSamples);

        std::copy_n (destination, 2, source);
        numSamples *= 2;
    }

    auto& top = levels.back().samples;
    return { top[0].data(), top[1].data(), numSamples };
}

void Oversampler::down (float* left, float* right, int numSamples)
{
    auto& top = levels.empty() ? unprocessed : levels.back().samples;
    float* topChannels[] { top[0].data(), top[1].data() };
    padding.process (topChannels, numSamples * options.factor);

    if (levels.empty())
    {
        std::copy_n (topChannels[0], numSamples, left);
        std::copy_n (topChannels[1], numSamples, right);
        return;
    }

    for (auto i = levels.size(); i-- > 0;)
    {
        auto& level = levels[i];
        const float* source[] { level.samples[0].data(), level.samples[1].data() };
        float* destination[] { left, right };

        if (i > 0)
        {
            destination[0] = levels[i - 1].samples[0].data();
            destination[1] = levels[i - 1].samples[1].data();
        }

        if (options.filter == Filter::linearPhase)
            level.fir.down (source, destination, numSamples << i);
        else
            level.iir.down (source, destination, numSamples << i);
    }
}

void Oversampler::Padding::prepare (double samples)
{
    int whole = (int) std::lround (samples);
    isFractional = std::abs (samples - whole) > 1.0e-6;

    if (isFractional)
    {
        // The all-pass covers the fraction plus one whole sample at most, 0.5 to 1.5 in all.
        whole = (int) std::floor (samples - 0.5);
        const double fraction = samples - whole;
        coefficient = (float) ((1.0 - fraction) / (1.0 + fraction));
    }

    for (auto& channel : ring)
        channel.assign ((std::size_t) whole, 0.0f);

    reset();
}

void Oversampler::Padding::reset()
{
    for (auto& channel : ring)
        std::fill (channel.begin(), channel.end(), 0.0f);

    position = 0;
    previousIn = previousOut = {};
}

void Oversampler::Padding::process (float* const* channels, int numSamples)
{
    const auto length = ring[0].size();

    if (length > 0)
    {
        auto next = position;

        for (std::size_t c = 0; c < 2; ++c)
        {
            next = position;

            for (int n = 0; n < numSamples; ++n)
            {
                std::swap (ring[c][next], channels[c][n]);
                next = next + 1 == length ? 0 : next + 1;
            }
        }

        position = next;
    }

    if (isFractional)
    {
        // Both channels share a loop because each one spends most of its time waiting for its own last output.
        float leftIn = previousIn[0], rightIn = previousIn[1], leftOut = previousOut[0], rightOut = previousOut[1];

        for (int n = 0; n < numSamples; ++n)
        {
            const float left = channels[0][n], right = channels[1][n];
            leftOut = (coefficient * left + leftIn) - coefficient * leftOut;
            rightOut = (coefficient * right + rightIn) - coefficient * rightOut;
            leftIn = left;
            rightIn = right;
            channels[0][n] = leftOut;
            channels[1][n] = rightOut;
        }

        previousIn = { leftIn, rightIn };
        previousOut = { leftOut, rightOut };
    }
}
}
