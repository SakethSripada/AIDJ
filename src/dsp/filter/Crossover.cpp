#include "Crossover.h"
#include "dsp/core/FastMath.h"

namespace spritz::dsp
{
namespace
{
constexpr int chunk = 32;
}

void Crossover::Split::update (double rate)
{
    const double g = fastTanPi (std::min (0.49, hz.next() / rate)), k = std::sqrt (2.0);
    lowPass = StereoSection::Coefficients::fromSvf (g, k, 0, 0, 1);
    highPass = StereoSection::Coefficients::fromSvf (g, k, 1, 0, 0);
    allPass = StereoSection::Coefficients::fromSvf (g, k, 1, -k, 1);
}

void Crossover::prepare (double newRate, int maxBlockSize)
{
    sampleRate = newRate;

    for (auto& s : splits)
        s.hz.prepare (sampleRate, 0.02);

    for (auto& band : outputs)
        for (auto& channel : band)
            channel.assign ((std::size_t) maxBlockSize, 0.0f);

    reset();
}

void Crossover::reset()
{
    for (auto& s : splits)
    {
        s.hz.snap (s.hz.targetValue());
        s.update (sampleRate);

        for (auto* sections : { &s.lows, &s.highs })
            for (auto& section : *sections)
                section.reset();

        for (auto& turn : s.turns)
            turn.reset();
    }
}

void Crossover::setFrequencies (std::span<const float> hz)
{
    const bool isNewCount = (int) hz.size() != numSplits;
    numSplits = std::clamp ((int) hz.size(), 1, maxSplits);

    for (std::size_t i = 0; i < (std::size_t) numSplits; ++i)
        splits[i].hz.setTarget (hz[i]);

    if (isNewCount)
        reset();
}

void Crossover::process (const float* left, const float* right, int numSamples)
{
    for (int start = 0; start < numSamples;)
    {
        bool isMoving = false;

        for (int i = 0; i < numSplits; ++i)
            isMoving |= splits[(std::size_t) i].hz.isMoving();

        const int n = isMoving ? 1 : std::min (chunk, numSamples - start);
        std::array<std::array<Double2, chunk>, maxBands> bands;
        auto& input = bands[(std::size_t) numSplits];       // holds what is above the splits so far

        for (int i = 0; i < n; ++i)
            input[(std::size_t) i] = Double2 (left[start + i], right[start + i]);

        for (std::size_t s = 0; s < (std::size_t) numSplits; ++s)
        {
            auto& split = splits[s];

            if (split.hz.isMoving())
                split.update (sampleRate);

            auto& low = bands[s];
            std::copy_n (input.begin(), n, low.begin());

            for (auto& section : split.lows)
                section.process (low.data(), n, split.lowPass);

            for (auto& section : split.highs)
                section.process (input.data(), n, split.highPass);

            for (std::size_t below = 0; below < s; ++below)
                split.turns[below].process (bands[below].data(), n, split.allPass);
        }

        for (std::size_t b = 0; b <= (std::size_t) numSplits; ++b)
            for (int i = 0; i < n; ++i)
            {
                outputs[b][0][(std::size_t) (start + i)] = (float) bands[b][(std::size_t) i].first();
                outputs[b][1][(std::size_t) (start + i)] = (float) bands[b][(std::size_t) i].second();
            }

        start += n;
    }
}
}
