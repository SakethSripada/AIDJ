#include "../Distributions.h"
#include "DeviceTests.h"
#include "PeakMeasurement.h"
#include "Spectrum.h"
#include "dsp/devices/limiter/LimiterDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
const Factory create = LimiterDevice::create;

double samplePeak (const Stereo& s)
{
    float peak = 0;
    for (auto* channel : { &s.left, &s.right })
        for (float x : *channel)
            peak = std::max (peak, std::abs (x));
    return 20.0 * std::log10 ((double) peak);
}

/** Removes everything above 20 kHz, where a true peak isn't well defined. */
void bandLimit (std::vector<float>& x, double rate)
{
    constexpr int half = 400;
    const double cutoff = 19500.0 / rate;
    std::vector<double> taps;
    for (int i = -half; i <= half; ++i)
        taps.push_back ((i == 0 ? 2.0 * cutoff : std::sin (twoPi * cutoff * i) / (pi * i)) * kaiserWindow ((double) i / (half + 1), 9.0));

    std::vector<float> result (x.size());
    for (std::size_t n = 2 * half; n < x.size(); ++n)
    {
        double sum = 0;
        for (std::size_t i = 0; i < taps.size(); ++i)
            sum += taps[i] * x[n - i];
        result[n] = (float) sum;
    }
    x = result;
}

struct Material
{
    const char* name;
    Stereo audio;
};

std::vector<Material> hardMaterial (double rate)
{
    const auto length = (std::size_t) (rate * 0.3);
    std::vector<Material> all;

    auto n = noise (1.0f, length);
    all.push_back ({ "noise", n });

    // Sampled 45 degrees off its peaks, a sine at a quarter of the rate reads 3 dB low.
    Stereo quarter (length);
    for (std::size_t i = 0; i < length; ++i)
        quarter.left[i] = quarter.right[i] = 1.4f * (float) std::sin (pi / 2.0 * (double) i + pi / 4.0);
    all.push_back ({ "quarter rate sine", quarter });

    for (double hz : { 11000.0, 17000.0, 19000.0 })
        all.push_back ({ "high sine", sine (hz + 1.7, 1.5f, rate, length) });

    Stereo beat (length);
    for (std::size_t i = 0; i < length; ++i)
    {
        const double t = std::fmod ((double) i / rate, 0.15);
        beat.left[i] = beat.right[i] = (float) (1.5 * std::sin (twoPi * 50.0 * t) * std::exp (-t * 6.0) + (t < 0.0005 ? 2.0 : 0.0));
    }
    all.push_back ({ "808 with clicks", beat });

    Stereo square (length);
    for (std::size_t i = 0; i < length; ++i)
        square.left[i] = square.right[i] = i / 6000 % 2 == 0 ? 0.1f : (std::fmod ((double) i * 997.0 / rate, 1.0) < 0.5 ? 1.0f : -1.0f);
    all.push_back ({ "square bursts", square });

    for (auto& m : all)
    {
        bandLimit (m.audio.left, rate);
        bandLimit (m.audio.right, rate);
    }

    return all;
}
}

TEST_CASE ("limiter: common checks", "[limiter]")
{
    checkCommon (create);
    checkNoClicks (create);
    checkLatency (*prepared (create));
}

TEST_CASE ("limiter: true peaks stay under the ceiling", "[limiter]")
{
    const double rate = GENERATE (44100.0, 48000.0, 96000.0);
    double worst = -200;

    for (const auto& [name, audio] : hardMaterial (rate))
        for (float lookahead : { 0.5f, 1.5f, 5.0f })
            for (float clipAmount : { 0.0f, 70.0f })
            {
                auto device = create();
                set (*device, "gain", 9);
                set (*device, "ceiling", -1);
                set (*device, "lookahead", lookahead);
                set (*device, "clipAmount", clipAmount);
                device->prepare ({ rate, 512 });
                auto output = audio;
                run (*device, output, 512);
                const double peak = std::max (truePeakDb (output.left), truePeakDb (output.right));
                INFO (name << " at " << rate << " with lookahead " << lookahead << " and clip " << clipAmount);
                CHECK (peak <= -1.0);
                worst = std::max (worst, peak);
            }

    // It should also come close to the ceiling, or the loudness is wasted.
    CHECK (worst > -1.15);
}

TEST_CASE ("limiter: sample peaks never pass the ceiling whatever the input", "[limiter]")
{
    std::mt19937 random (3);
    const auto pick = [&] (float low, float high) { return spritz::test::between (random, low, high); };
    auto device = prepared (create);
    double worst = -200;

    for (int round = 0; round < 600; ++round)
    {
        const float ceiling = pick (-12, 0);
        set (*device, "ceiling", ceiling);
        set (*device, "gain", pick (0, 30));
        set (*device, "release", pick (5, 1000));
        set (*device, "autoRelease", round % 3 == 0 ? 1.0f : 0.0f);
        set (*device, "stereoLink", pick (0, 100));
        set (*device, "clipAmount", round % 4 == 0 ? pick (0, 100) : 0.0f);
        set (*device, "truePeak", round % 2 == 0 ? 1.0f : 0.0f);
        device->reset();

        auto audio = noise (dbToGain (pick (-30, 24)), 48000, (unsigned) round);
        for (std::size_t i = 0; i < audio.size(); ++i)      // bursts and gaps
        {
            const float level = std::sin ((float) i * 0.0007f * (float) (round % 7 + 1)) > 0.3f ? 1.0f : 0.01f;
            audio.left[i] *= level;
            audio.right[i] *= round % 5 == 0 ? 0.2f : level;
        }

        run (*device, audio, 512);
        worst = std::max (worst, samplePeak (audio) - ceiling);
    }

    CHECK (worst <= 0.0);
}

TEST_CASE ("limiter: leaves sound under the ceiling alone", "[limiter]")
{
    auto device = prepared (create);
    const auto input = noise (0.2f, 48000);
    auto output = input;
    run (*device, output, 512);

    Stereo delayed (input.size());
    const auto latency = (std::ptrdiff_t) device->latencySamples();
    std::copy (input.left.begin(), input.left.end() - latency, delayed.left.begin() + latency);
    std::copy (input.right.begin(), input.right.end() - latency, delayed.right.begin() + latency);
    CHECK (output.left == delayed.left);
    CHECK (output.right == delayed.right);
}

TEST_CASE ("limiter: limiting bass doesn't distort it", "[limiter]")
{
    constexpr std::size_t size = 65536;
    const auto bin = exactBin (50, 48000, size);

    for (bool automatic : { true, false })
    {
        auto device = create();
        set (*device, "ceiling", 0);
        set (*device, "gain", 6.1f);
        set (*device, "autoRelease", automatic ? 1.0f : 0.0f);
        device->prepare ({});
        auto audio = sine ((double) bin * 48000 / size, 1.0f, 48000, size * 2);
        run (*device, audio, 512);
        CHECK (distortionDb (spectrumDb (audio.left.data() + size, size), bin) < -80.0);
        CHECK (device->meterValue (0) == Approx (6.2).margin (0.05));
    }
}

TEST_CASE ("limiter: release recovers in the set time", "[limiter]")
{
    for (float release : { 50.0f, 300.0f })
    {
        auto device = create();
        set (*device, "ceiling", 0);
        set (*device, "truePeak", 0);
        set (*device, "autoRelease", 0);
        set (*device, "release", release);
        device->prepare ({});

        Stereo audio (96000);
        std::fill (audio.left.begin(), audio.left.end(), 0.1f);
        std::fill (audio.left.begin(), audio.left.begin() + 24000, 2.0f);
        audio.right = audio.left;
        run (*device, audio, 512);

        // The gain falls to a half and recovers, after a hold of 10 ms.
        const auto start = (std::size_t) (24000 + device->latencySamples() + 480);
        const auto recovered = std::find_if (audio.left.begin() + (long) start, audio.left.end(),
                                             [] (float x) { return x >= 0.1f * (1.0f - 0.5f * std::exp (-1.0f)); });
        const double milliseconds = (double) (recovered - audio.left.begin() - (long) start) / 48.0;
        CHECK (milliseconds == Approx (release).epsilon (0.05));
    }
}

TEST_CASE ("limiter: matches the loudness of its input", "[limiter]")
{
    auto device = create();
    set (*device, "gain", 12);
    set (*device, "matchLoudness", 1);
    device->prepare ({});
    const auto input = sine (1000, 0.1f, 48000, 48000 * 6);
    auto output = input;
    run (*device, output, 512);
    const std::vector<float> settled (output.left.end() - 48000, output.left.end());
    CHECK (levelAt (settled, 1000, 48000) == Approx (-20.0).margin (0.1));

    // The meters keep showing the real output.
    CHECK (device->meterValue (1) == Approx (-8.0).margin (0.1));
}

TEST_CASE ("limiter: switching clipping and loudness matching doesn't depend on the block size", "[limiter]")
{
    const auto render = [] (int blockSize)
    {
        auto device = prepared (create);
        set (*device, "gain", 12);
        Stereo result (0);

        for (int part = 0; part < 6; ++part)
        {
            set (*device, "clipAmount", part % 2 == 0 ? 0.0f : 60.0f);
            set (*device, "matchLoudness", part < 3 ? 1.0f : 0.0f);
            auto audio = noise (0.4f, 4800, (unsigned) part);
            run (*device, audio, blockSize);
            result.left.insert (result.left.end(), audio.left.begin(), audio.left.end());
            result.right.insert (result.right.end(), audio.right.begin(), audio.right.end());
        }

        return result;
    };

    const auto reference = render (480);
    for (int blockSize : { 1, 37, 512 })
        CHECK (differenceDb (reference, render (blockSize)) < -100.0);
}
