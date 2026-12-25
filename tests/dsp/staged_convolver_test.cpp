#include "DeviceTests.h"
#include "dsp/spectral/StagedConvolver.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
/** Noise that dies away to -60 dB at its end, like a room. */
std::vector<float> room (std::size_t length, unsigned seed)
{
    auto taps = noise (0.05f, length, seed).left;

    for (std::size_t i = 0; i < length; ++i)
        taps[i] *= (float) std::exp (-6.9 * (double) i / (double) length);

    return taps;
}

/** Direct convolution of sparse input, in double precision. */
std::vector<double> direct (const std::vector<float>& input, const std::vector<float>& taps)
{
    std::vector<double> output (input.size());

    for (std::size_t i = 0; i < input.size(); ++i)
        if (input[i] != 0.0f)
            for (std::size_t t = 0; t < taps.size() && i + t < output.size(); ++t)
                output[i + t] += (double) input[i] * taps[t];

    return output;
}

/** One loud sample in every `spacing`, at irregular places. */
Stereo sparse (std::size_t length, std::size_t spacing)
{
    const auto values = noise (0.9f, length, 77);
    Stereo audio (length);

    for (std::size_t i = 0; i + spacing < length; i += spacing)
    {
        audio.left[i + (std::size_t) (std::abs (values.right[i]) * (float) spacing)] = values.left[i];
        audio.right[i + (std::size_t) (std::abs (values.left[i]) * (float) spacing)] = values.right[i];
    }

    return audio;
}

void process (StagedConvolver& convolver, Stereo& audio, std::size_t from, std::size_t to, std::size_t blockSize)
{
    for (auto start = from; start < to; start += blockSize)
        convolver.process (audio.left.data() + start, audio.right.data() + start, (int) std::min (blockSize, to - start));
}

/** The largest difference compared with the largest value, in dB. */
double errorDb (const std::vector<float>& output, const std::vector<double>& expected)
{
    double worst = 1.0e-30, loudest = 0;

    for (std::size_t i = 0; i < output.size(); ++i)
    {
        worst = std::max (worst, std::abs (output[i] - expected[i]));
        loudest = std::max (loudest, std::abs (expected[i]));
    }

    return 20.0 * std::log10 (worst / loudest);
}
}

TEST_CASE ("the staged convolver matches direct convolution without delay", "[dsp][spectral]")
{
    // Lengths on both sides of every change of partition size.
    for (const std::size_t length : { 1u, 64u, 65u, 512u, 513u, 3000u, 4096u, 4097u, 40000u })
        for (const std::size_t blockSize : { 1u, 37u, 64u, 512u, 3000u })
        {
            if (blockSize == 1 && length > 5000)
                continue;

            const auto left = room (length, 3), right = room (length, 4);
            StagedConvolver convolver;
            convolver.prepare ((int) length);
            convolver.setKernel (std::make_shared<ConvolutionKernel> (left, right));
            convolver.reset();

            const auto input = sparse (60000, 211);
            auto output = input;
            process (convolver, output, 0, output.size(), blockSize);
            INFO (length << " taps in blocks of " << blockSize);
            CHECK (errorDb (output.left, direct (input.left, left)) < -110);
            CHECK (errorDb (output.right, direct (input.right, right)) < -110);
        }
}

TEST_CASE ("the staged convolver mixes the channels of a true stereo response", "[dsp][spectral]")
{
    std::array<std::vector<float>, 4> paths;
    for (unsigned p = 0; p < 4; ++p)
        paths[p] = room (12000 - 500 * p, 10 + p);

    StagedConvolver convolver;
    convolver.prepare (12000);
    convolver.setKernel (std::make_shared<ConvolutionKernel> (std::array<std::span<const float>, 4> { paths[0], paths[1], paths[2], paths[3] }));
    convolver.reset();

    const auto input = sparse (40000, 97);
    auto output = input;
    process (convolver, output, 0, output.size(), 100);

    auto left = direct (input.left, paths[0]), right = direct (input.right, paths[1]);
    const auto rightToLeft = direct (input.right, paths[2]), leftToRight = direct (input.left, paths[3]);

    for (std::size_t i = 0; i < left.size(); ++i)
    {
        left[i] += rightToLeft[i];
        right[i] += leftToRight[i];
    }

    CHECK (errorDb (output.left, left) < -110);
    CHECK (errorDb (output.right, right) < -110);
}

TEST_CASE ("a new response fades in and carries on the old sound", "[dsp][spectral]")
{
    const std::size_t size = 80000, change = 20000;
    const auto before = room (30000, 1), after = room (20000, 2);
    StagedConvolver convolver;
    convolver.prepare (30000);
    convolver.setKernel (std::make_shared<ConvolutionKernel> (before, before));
    convolver.reset();

    const auto input = sparse (size, 211);
    auto output = input;
    process (convolver, output, 0, change, 64);
    convolver.setKernel (std::make_shared<ConvolutionKernel> (after, after));
    process (convolver, output, change, size, 64);

    // One of the two at both ends, and in between a straight fade from one to the other.
    const auto old = direct (input.left, before), next = direct (input.left, after);
    const std::size_t fadeStart = 22528, fadeLength = 2048;
    std::vector<double> expected (size);

    for (std::size_t i = 0; i < size; ++i)
    {
        const double share = std::clamp (((double) i - (double) fadeStart) / (double) fadeLength, 0.0, 1.0);
        expected[i] = old[i] + share * (next[i] - old[i]);
    }

    CHECK (errorDb (output.left, expected) < -110);

    // No response is warmUp, reached the same way.
    convolver.setKernel (nullptr);
    Stereo rest (20000);
    std::fill (rest.left.begin(), rest.left.end(), 0.5f);
    process (convolver, rest, 0, rest.size(), 256);
    CHECK (std::all_of (rest.left.begin() + 12000, rest.left.end(), [] (float x) { return x == 0.0f; }));
}

TEST_CASE ("the staged convolver spreads its work", "[dsp][spectral]")
{
    constexpr int blockSize = 64, blocksInCycle = 2048 / blockSize;

    for (const std::size_t length : { 24000u, 4u * 48000u })
    {
        const auto taps = room (length, 5);
        StagedConvolver convolver;
        convolver.prepare ((int) length);
        convolver.setKernel (std::make_shared<ConvolutionKernel> (taps, taps));
        convolver.reset();

        // The long partitions only begin once the first of them has filled up.
        auto warmUp = noise (0.1f, 48000);
        process (convolver, warmUp, 0, 40960, blockSize);

        // The same work comes round every 2048 samples, so the fastest of many rounds is free of
        // whatever else the machine is doing.
        std::array<double, blocksInCycle> fastest;
        fastest.fill (std::numeric_limits<double>::max());
        auto audio = noise (0.1f, blockSize);

        for (int cycle = 0; cycle < 200; ++cycle)
            for (auto& best : fastest)
            {
                const auto start = std::chrono::steady_clock::now();
                convolver.process (audio.left.data(), audio.right.data(), blockSize);
                const std::chrono::duration<double> taken = std::chrono::steady_clock::now() - start;
                best = std::min (best, taken.count());
                std::copy_n (noise (0.1f, blockSize, (unsigned) cycle).left.begin(), blockSize, audio.left.begin());
            }

        double sum = 0;
        for (double t : fastest)
            sum += t;

        const double mean = sum / blocksInCycle, longest = *std::max_element (fastest.begin(), fastest.end());
        UNSCOPED_INFO (length << " taps: " << 100.0 * mean * 48000 / blockSize << " % of a core, longest block " << longest / mean << " times the mean");
        CHECK (longest < 3 * mean);
    }
}
