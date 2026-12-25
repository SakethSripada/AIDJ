#include "DeviceTests.h"
#include "dsp/dynamics/GainComputer.h"
#include "dsp/dynamics/SlidingMax.h"
#include "dsp/dynamics/TruePeak.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <random>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

TEST_CASE ("the sliding maximum agrees with a direct search", "[dynamics]")
{
    std::mt19937 random (5);
    std::vector<int> values (5000), windows (5000);
    SlidingMax<int> fast;
    fast.prepare (200);

    for (std::size_t i = 0; i < values.size(); ++i)
    {
        values[i] = (int) (random() % 1000);
        windows[i] = 1 + (int) (i / 1000) * 49;     // grows, as when a hold time is turned up
        const auto window = std::min (i + 1, (std::size_t) windows[i]);
        const int expected = *std::max_element (values.begin() + (long) (i + 1 - window), values.begin() + (long) i + 1);
        const int actual = fast.push (values[i], windows[i]);

        // Just after growing, the queue may have dropped values that would now be back inside.
        if (i % 1000 >= 200)
            REQUIRE (actual == expected);
    }
}

TEST_CASE ("the feedback rate is one below the knee and the ratio above it", "[dynamics]")
{
    const float slope = reductionSlope (4.0f);
    CHECK (feedbackRate (-40, -20, 6, slope) == 1.0f);
    CHECK (feedbackRate (0, -20, 6, slope) == Approx (4.0f));
    CHECK (feedbackRate (0, -20, 0, slope) == Approx (4.0f));

    float previous = 1;
    for (float level = -24; level < -10; level += 0.1f)
    {
        const float rate = feedbackRate (level, -20, 6, slope);
        CHECK (rate >= previous - 1.0e-4f);
        previous = rate;
    }
}

TEST_CASE ("the true peak meter reads between samples", "[dynamics]")
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (double hz : { 997.0, rate / 4.0, rate / 6.0, 20000.0 })
        {
            // A phase chosen so that, at simple fractions of the rate, no sample lands on a peak.
            Stereo audio ((std::size_t) rate / 4);
            const double phase = pi * hz / rate;

            for (std::size_t i = 0; i < audio.size(); ++i)
            {
                const double fade = std::min (1.0, (double) i / 1000.0);
                audio.left[i] = (float) (0.5 * fade * std::cos (twoPi * hz * (double) i / rate + phase));
            }

            TruePeakMeter meter;
            meter.prepare (rate);
            meter.process (audio.left.data(), audio.right.data(), (int) audio.size());
            INFO ("rate " << rate << " tone " << hz);
            CHECK (gainToDb (meter.value()) == Approx (-6.02).margin (0.05));
        }
}
