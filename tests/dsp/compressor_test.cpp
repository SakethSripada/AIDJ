#include "DeviceTests.h"
#include "PinnedDevice.h"
#include "Spectrum.h"
#include "dsp/devices/compressor/CompressorDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <tuple>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
const Factory create = CompressorDevice::create;
using Values = std::initializer_list<std::pair<std::string_view, float>>;
using P = CompressorParameters;

std::unique_ptr<Processor> with (Values values, Setup setup = {})
{
    auto device = create();
    for (auto& [id, value] : values)
        set (*device, id, value);
    device->prepare (setup);
    return device;
}

Stereo constant (float value, std::size_t n)
{
    Stereo s (n);
    std::fill (s.left.begin(), s.left.end(), value);
    s.right = s.left;
    return s;
}

/** A sound's level with a compressor's formula applied, computed independently of the device. */
double curve (double x, double threshold, double ratio, double knee)
{
    if (2.0 * (x - threshold) < -knee)
        return x;
    if (2.0 * std::abs (x - threshold) <= knee)
        return x + (1.0 / ratio - 1.0) * std::pow (x - threshold + knee / 2.0, 2.0) / (2.0 * knee);
    return threshold + (x - threshold) / ratio;
}

Stereo delayedBy (const Stereo& input, int samples)
{
    Stereo result (input.size());
    std::copy (input.left.begin(), input.left.end() - samples, result.left.begin() + samples);
    std::copy (input.right.begin(), input.right.end() - samples, result.right.begin() + samples);
    return result;
}

/** Milliseconds from `start` until the gain in dB has covered 63.2% of the way to its final value. */
double settlingTime (const Stereo& input, const Stereo& output, std::size_t start, std::size_t end, double rate)
{
    const auto gain = [&] (std::size_t i) { return 20.0 * std::log10 (output.left[i] / input.left[i]); };
    const double from = gain (start - 1), to = gain (end - 1);

    for (auto i = start; i < end; ++i)
        if (std::abs (gain (i) - from) >= (1.0 - std::exp (-1.0)) * std::abs (to - from))
            return 1000.0 * (double) (i - start + 1) / rate;

    return -1;
}
}

TEST_CASE ("compressor: common checks", "[compressor]")
{
    checkCommon (create);
    checkNoClicks (create);

    for (float lookahead : { 0.0f, 1.0f, 4.0f })
        checkLatency (*with ({ { "lookahead", lookahead } }));
}

TEST_CASE ("compressor: every style survives the common checks", "[compressor]")
{
    const float style = GENERATE (1.0f, 2.0f, 3.0f);
    const auto styled = pinned (create, { { "style", style } });
    checkCommon (styled);
    checkNoClicks (styled);
}

TEST_CASE ("compressor: follows its static curve", "[compressor]")
{
    const float style = GENERATE (0.0f, 1.0f, 2.0f, 3.0f);

    for (const auto& [threshold, ratio, knee] : { std::tuple { -18.0f, 4.0f, 6.0f }, { -40.0f, 2.0f, 24.0f },
                                                  { -10.0f, 20.0f, 0.0f }, { -30.0f, 100.0f, 12.0f }, { -20.0f, 0.8f, 6.0f } })
    {
        auto device = with ({ { "style", style }, { "threshold", threshold }, { "ratio", ratio }, { "knee", knee }, { "range", 60 },
                              { "attack", 1 }, { "release", 20 } });

        for (double level = -80; level <= 12; level += 4)
        {
            device->reset();
            auto audio = constant (dbToGain ((float) level), 48000);
            run (*device, audio, 512);
            const double expected = curve (level, threshold, ratio == 100.0f ? 1.0e9 : ratio, knee);
            INFO ("style " << style << " threshold " << threshold << " ratio " << ratio << " knee " << knee << " level " << level);
            CHECK (gainToDb (audio.left.back()) == Approx (expected).margin (0.1));
        }
    }
}

TEST_CASE ("compressor: attack and release take the set time", "[compressor]")
{
    const double rate = GENERATE (44100.0, 48000.0, 96000.0);

    for (float style : { 0.0f, 1.0f })
        for (const auto& [attack, release] : { std::pair { 0.5f, 50.0f }, { 10.0f, 100.0f }, { 100.0f, 20.0f }, { 30.0f, 800.0f } })
        {
            auto device = with ({ { "style", style }, { "threshold", -20 }, { "knee", 0 }, { "hold", 0 },
                                  { "attack", attack }, { "release", release } }, { rate, 512 });
            const auto up = (std::size_t) (0.1 * rate), down = up + (std::size_t) (rate * 1.2), end = down + (std::size_t) (rate * 6);
            auto input = constant (0.05f, end);
            std::fill (input.left.begin() + (long) up, input.left.begin() + (long) down, 0.8f);
            input.right = input.left;
            auto output = input;
            run (*device, output, 512);
            INFO ("style " << style << " at " << rate << " attack " << attack << " release " << release);
            CHECK (settlingTime (input, output, up, down, rate) == Approx (attack).epsilon (0.05));
            CHECK (settlingTime (input, output, down, end, rate) == Approx (release).epsilon (0.05));
        }
}

TEST_CASE ("compressor: feedback detection keeps the set attack and is stable at its fastest", "[compressor]")
{
    // A short RMS time takes the detector's own delay out of the measurement.
    for (float ratio : { 2.0f, 10.0f, 100.0f })
        for (float attack : { 0.02f, 3.0f, 30.0f })
        {
            auto device = with ({ { "style", P::glue }, { "ratio", ratio }, { "threshold", -20 }, { "knee", 0 }, { "rmsTime", 1 },
                                  { "attack", attack }, { "release", 5 } });
            auto input = constant (0.05f, 48000);
            std::fill (input.left.begin() + 4800, input.left.end(), 0.8f);
            input.right = input.left;
            auto output = input;
            run (*device, output, 512);
            INFO ("ratio " << ratio << " attack " << attack);

            if (attack == 30.0f)
                CHECK (settlingTime (input, output, 4800, 48000, 48000) == Approx (attack).epsilon (0.05));

            // Once down, the gain mustn't ring.
            for (std::size_t i = 40000; i < 48000; ++i)
                REQUIRE (output.left[i] == Approx (output.left[39999]).epsilon (1.0e-4));
        }
}

TEST_CASE ("compressor: styles shape time as described", "[compressor]")
{
    const auto gainAfter = [] (Values values, double burstSeconds, double secondsAfterStart)
    {
        auto device = with (values);
        const auto length = (std::size_t) (48000 * (secondsAfterStart + 0.001));
        auto input = constant (0.01f, length);
        std::fill_n (input.left.begin(), std::min (length, (std::size_t) (48000 * burstSeconds)), 0.8f);
        input.right = input.left;
        auto output = input;
        run (*device, output, 512);
        const auto i = (std::size_t) (48000 * secondsAfterStart);
        return 20.0 * std::log10 (output.left[i] / input.left[i]);
    };

    // Early in the attack, Punch has turned a hit down much less than Clean.
    const double clean = gainAfter ({ { "attack", 20 } }, 1, 0.003), punch = gainAfter ({ { "attack", 20 }, { "style", P::punch } }, 1, 0.003);
    CHECK (punch > clean * 0.5);

    // After a short hit Opto recovers like Clean, and after a long one much more slowly.
    const auto remaining = [&] (float style, double burst) { return gainAfter ({ { "style", style }, { "release", 200 }, { "hold", 0 } }, burst, burst + 0.2); };
    CHECK (remaining (P::opto, 0.05) == Approx (remaining (P::clean, 0.05)).epsilon (0.15));
    CHECK (remaining (P::opto, 3.0) < 1.8 * remaining (P::clean, 3.0));

    // Auto release does the same between a hit and a sustained sound.
    const auto automatic = [&] (double burst) { return gainAfter ({ { "autoRelease", 1 }, { "attack", 1 }, { "hold", 0 } }, burst, burst + 0.15); };
    CHECK (automatic (0.01) > -2.0);
    CHECK (automatic (1.0) < -4.5);
}

TEST_CASE ("compressor: hold removes distortion from bass", "[compressor]")
{
    constexpr std::size_t size = 65536;
    const auto bin = exactBin (50, 48000, size);
    const auto distortion = [&] (float hold, float release, float style)
    {
        auto device = with ({ { "attack", 1 }, { "release", release }, { "hold", hold }, { "style", style } });
        auto audio = sine ((double) bin * 48000 / size, 0.5f, 48000, size * 3);
        run (*device, audio, 512);
        CHECK (device->meterValue (0) > 4.0f);
        return distortionDb (spectrumDb (audio.left.data() + 2 * size, size), bin);
    };

    CHECK (distortion (10, 60, P::clean) < -90.0);
    CHECK (distortion (10, 200, P::clean) < -90.0);
    CHECK (distortion (10, 60, P::punch) < -90.0);
    CHECK (distortion (10, 60, P::opto) < -90.0);
    CHECK (distortion (0, 60, P::clean) > -50.0);
}

TEST_CASE ("compressor: the RMS detector reads the average level", "[compressor]")
{
    auto device = with ({ { "detector", 100 }, { "knee", 0 }, { "ratio", 100 }, { "rmsTime", 100 }, { "threshold", -20 } });
    auto audio = sine (1000, 0.5f, 48000, 96000);
    run (*device, audio, 512);
    const std::vector<float> settled (audio.left.end() - 24000, audio.left.end());

    // A sine's average level is 3 dB below its peak.
    CHECK (levelAt (settled, 1000, 48000) == Approx (-20.0 + 3.01).margin (0.1));
}

TEST_CASE ("compressor: ducks in time with its sidechain", "[compressor]")
{
    for (float lookahead : { 0.0f, 3.0f })
    {
        auto device = with ({ { "attack", 0.02f }, { "threshold", -40 }, { "lookahead", lookahead } });
        const auto input = sine (1000, 0.5f, 48000, 48000);
        Stereo kick (48000);
        for (std::size_t i = 12000; i < 24000; ++i)
            kick.left[i] = (float) std::cos (twoPi * 55.0 * (double) (i - 12000) / 48000);

        auto output = input;
        run (*device, output, 512, {}, &kick);
        const auto expected = delayedBy (input, device->latencySamples());

        // Untouched up to the sample where the kick is known about, and ducked straight after.
        for (std::size_t i = 0; i < 12000; ++i)
            REQUIRE (output.left[i] == expected.left[i]);

        CHECK (std::abs (output.left[12010]) < 0.1f * std::abs (expected.left[12010]) + 1.0e-3f);

        auto unchanged = input;
        const Stereo silence (48000);
        device->reset();
        run (*device, unchanged, 512, {}, &silence);
        CHECK (unchanged.left == expected.left);

        // With nothing routed to the sidechain it listens to its own input.
        auto compressed = input;
        device->reset();
        run (*device, compressed, 512);
        CHECK (std::abs (compressed.left[24012]) < 0.5f * std::abs (expected.left[24012]) + 1.0e-3f);
    }
}

TEST_CASE ("compressor: sidechain filters decide what triggers it", "[compressor]")
{
    const auto reduction = [] (Values values, double hz)
    {
        auto device = with (values);
        auto audio = sine (hz, 0.5f, 48000, 48000);
        run (*device, audio, 512);
        return device->meterValue (0);
    };

    CHECK (reduction ({}, 50) > 5.0f);
    CHECK (reduction ({ { "sidechainLowCut", 200 } }, 50) < 0.01f);
    CHECK (reduction ({ { "sidechainLowCut", 200 } }, 2000) == Approx (reduction ({}, 2000)).margin (0.1));
    CHECK (reduction ({ { "sidechainHighCut", 500 } }, 8000) < 0.01f);
    CHECK (reduction ({ { "sidechainBellGain", -24 }, { "sidechainBellFreq", 1000 } }, 1000) < 0.05f);     // the onset still shows

    auto device = with ({ { "sidechainListen", 1 }, { "sidechainLowCut", 1000 }, { "lookahead", 2 } });
    CHECK (responseDb (*device, 5000, 48000) == Approx (0.0).margin (0.1));
    CHECK (responseDb (*device, 250, 48000) == Approx (-48.0).margin (1.0));
}

TEST_CASE ("compressor: parallel mix stays in phase", "[compressor]")
{
    const auto input = noise (0.5f, 48000);
    const auto render = [&] (float mix, float bypass)
    {
        auto device = with ({ { "mix", mix }, { "lookahead", 4 }, { "bypass", bypass }, { "threshold", -30 } });
        auto audio = input;
        run (*device, audio, 512);
        return audio;
    };

    const auto wet = render (100, 0), half = render (50, 0);
    const auto dry = delayedBy (input, 480);
    Stereo sum (input.size());

    for (std::size_t i = 0; i < sum.size(); ++i)
    {
        sum.left[i] = 0.5f * (wet.left[i] + dry.left[i]);
        sum.right[i] = 0.5f * (wet.right[i] + dry.right[i]);
    }

    CHECK (differenceDb (half, sum) < -120.0);
    CHECK (render (100, 1).left == dry.left);
    CHECK (differenceDb (render (0, 0), dry) < -140.0);
}

TEST_CASE ("compressor: stereo link and range", "[compressor]")
{
    const auto levels = [] (Values values)
    {
        auto device = with (values);
        auto audio = constant (0.5f, 48000);
        std::fill (audio.right.begin(), audio.right.end(), 0.01f);
        run (*device, audio, 512);
        return std::pair { gainToDb (audio.left.back() / 0.5f), gainToDb (audio.right.back() / 0.01f) };
    };

    const auto linked = levels ({ { "stereoLink", 100 } }), separate = levels ({ { "stereoLink", 0 } });
    CHECK (linked.first == Approx (linked.second).margin (0.01));
    CHECK (separate.first == Approx (linked.first).margin (0.01));
    CHECK (separate.second == Approx (0.0).margin (0.01));
    CHECK (levels ({ { "range", 3 }, { "ratio", 20 } }).first == Approx (-3.0).margin (0.01));
}
