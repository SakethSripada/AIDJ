#include "DeviceTests.h"
#include "dsp/core/Math.h"
#include "dsp/dynamics/DynamicsCore.h"
#include "dsp/dynamics/GainComputer.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
constexpr double rate = 48000;

DynamicsCore made (const DynamicsCore::Settings& settings)
{
    DynamicsCore core;
    core.prepare (rate, 0);
    core.setSettings (settings);
    core.reset();
    return core;
}

/** Runs audio through and returns the change of gain in dB at every sample. */
Stereo gainOf (DynamicsCore& core, const Stereo& audio)
{
    Stereo gain (audio.size());

    for (std::size_t start = 0; start < audio.size(); start += DynamicsCore::maxChunk)
    {
        const float* input[] { audio.left.data() + start, audio.right.data() + start };
        float* output[] { gain.left.data() + start, gain.right.data() + start };
        core.process (input, output, (int) std::min (audio.size() - start, (std::size_t) DynamicsCore::maxChunk));
    }

    for (auto* channel : { &gain.left, &gain.right })
        for (auto& x : *channel)
            x = -x;

    return gain;
}

float settledGain (const DynamicsCore::Settings& settings, float levelDb)
{
    auto core = made (settings);
    Stereo audio (48000);
    std::fill (audio.left.begin(), audio.left.end(), dbToGain (levelDb));
    audio.right = audio.left;
    return gainOf (core, audio).left.back();
}

using Curve = DynamicsCore::Curve;
}

TEST_CASE ("the dynamics core follows a curve above and another below", "[dsp][dynamics]")
{
    DynamicsCore::Settings s;
    s.above = { -30, 1, 0, 36 };                                // everything above comes down to the threshold
    s.below = { -41, Curve::upwardCompression (4), 0, 24 };     // 4:1 toward it from below

    CHECK (settledGain (s, 0) == Approx (-30).margin (0.05));
    CHECK (settledGain (s, -20) == Approx (-10).margin (0.05));
    CHECK (settledGain (s, -35) == Approx (0).margin (0.001));
    CHECK (settledGain (s, -51) == Approx (7.5).margin (0.05));
    CHECK (settledGain (s, -59) == Approx (13.5).margin (0.05));

    // Hiss between the notes stays where it is.
    CHECK (settledGain (s, -76) == Approx (0).margin (0.001));
    CHECK (settledGain (s, -90) == Approx (0).margin (0.001));

    s.below.rangeDb = 6;
    CHECK (settledGain (s, -59) == Approx (6).margin (0.05));
}

TEST_CASE ("the dynamics core expands what is below a threshold", "[dsp][dynamics]")
{
    DynamicsCore::Settings s;
    s.below = { -40, Curve::downwardExpansion (3), 0, 50 };
    CHECK (settledGain (s, -30) == Approx (0).margin (0.001));
    CHECK (settledGain (s, -50) == Approx (-20).margin (0.05));
    CHECK (settledGain (s, -90) == Approx (-50).margin (0.05));

    s.below.kneeDb = 12;
    CHECK (settledGain (s, -40) == Approx (-2 * 36.0 / 24).margin (0.05));
}

TEST_CASE ("attack and release mean the same on both halves of the dynamics core", "[dsp][dynamics]")
{
    // A step up by 20 dB and back down again.
    Stereo audio (3 * 48000);

    for (std::size_t i = 0; i < audio.size(); ++i)
        audio.left[i] = audio.right[i] = dbToGain (i / 48000 == 1 ? -30.0f : -50.0f);

    const auto milliseconds = [] (const std::vector<float>& gain, std::size_t start)
    {
        const float from = gain[start - 1], to = gain[start + 47999];
        std::size_t i = start;
        while (std::abs (gain[i] - from) < 0.632f * std::abs (to - from))
            ++i;
        return 1000.0 * (double) (i - start + 1) / rate;
    };

    for (const bool isBelow : { false, true })
    {
        INFO ("below " << isBelow);
        DynamicsCore::Settings s;
        s.timing.attackSeconds = 0.02;
        s.timing.releaseSeconds = 0.1;
        (isBelow ? s.below : s.above) = isBelow ? Curve { -30, 1, 0, 60 } : Curve { -50, 1, 0, 60 };
        auto core = made (s);
        const auto gain = gainOf (core, audio).left;
        CHECK (milliseconds (gain, 48000) == Approx (20).epsilon (0.02));
        CHECK (milliseconds (gain, 96000) == Approx (100).epsilon (0.02));
    }
}

TEST_CASE ("holding keeps an expander open through a low note", "[dsp][dynamics]")
{
    const auto note = sine (40, dbToGain (-35), rate, 48000);
    DynamicsCore::Settings s;
    s.below = { -40, Curve::downwardExpansion (20), 0, 80 };
    s.timing = { .attackSeconds = 0.0005, .releaseSeconds = 0.02 };
    const auto lowest = [&]
    {
        auto core = made (s);
        const auto gain = gainOf (core, note).left;
        return *std::min_element (gain.begin() + 4800, gain.end());
    };

    CHECK (lowest() < -3);
    s.holdSeconds = 0.015;                                      // longer than half a cycle
    CHECK (lowest() == 0);
}

TEST_CASE ("the dynamics core links channels by choice", "[dsp][dynamics]")
{
    DynamicsCore::Settings s;
    s.above = { -30, 1, 0, 60 };
    Stereo audio (48000);
    std::fill (audio.left.begin(), audio.left.end(), dbToGain (-10));
    std::fill (audio.right.begin(), audio.right.end(), dbToGain (-40));

    auto linked = made (s);
    const auto together = gainOf (linked, audio);
    CHECK (together.right == together.left);

    s.stereoLink = 0;
    auto separate = made (s);
    const auto apart = gainOf (separate, audio);
    CHECK (apart.left.back() == Approx (-20).margin (0.05));
    CHECK (apart.right.back() == 0);
}
