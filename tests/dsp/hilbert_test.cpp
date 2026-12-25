#include "DeviceTests.h"
#include "Spectrum.h"
#include "dsp/filter/DcBlocker.h"
#include "dsp/filter/HilbertPair.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

TEST_CASE ("the Hilbert pair shifts a tone without its mirror image", "[dsp][filter]")
{
    for (const double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (const double hz : { 25.0, 60.0, 440.0, 3000.0, 12000.0, 19000.0 })
        {
            HilbertPair pair;
            pair.prepare (rate);
            const auto tone = sine (hz, 0.5f, rate, (std::size_t) (rate * 6));
            const double shift = hz < 100 ? 11 : 200;
            std::vector<float> up (tone.size()), down (tone.size());

            for (std::size_t i = 0; i < tone.size(); ++i)
            {
                const auto rotating = pair.process (tone.left[i]);
                const double angle = twoPi * std::fmod (shift * (double) i / rate, 1.0);
                up[i] = (float) rotatePair (rotating, std::cos (angle), std::sin (angle));
                down[i] = (float) rotatePair (rotating, std::cos (angle), -std::sin (angle));
            }

            const auto start = (std::size_t) rate;
            const Spectrum above (up, rate, start), below (down, rate, start);
            INFO (hz << " Hz at " << rate);
            CHECK (above.levelDb (hz + shift) == Approx (-6.02).margin (0.02));
            CHECK (below.levelDb (hz - shift) == Approx (-6.02).margin (0.02));
            CHECK (above.levelDb (hz - shift) < -66);           // 60 dB below the tone
            CHECK (below.levelDb (hz + shift) < -66);
            CHECK (above.levelDb (hz) < -66);
        }
}

TEST_CASE ("the Hilbert pair is as exact at the lowest note of any rate", "[dsp][filter]")
{
    for (const double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        HilbertPair pair;
        pair.prepare (rate);
        const auto tone = sine (20, 0.5f, rate, (std::size_t) (rate * 6));
        std::vector<float> up;

        for (std::size_t i = 0; i < tone.size(); ++i)
        {
            const double angle = twoPi * std::fmod (11.0 * (double) i / rate, 1.0);
            up.push_back ((float) rotatePair (pair.process (tone.left[i]), std::cos (angle), std::sin (angle)));
        }

        const Spectrum shifted (up, rate, (std::size_t) rate);
        INFO ("at " << rate);
        CHECK (shifted.levelDb (9) - shifted.levelDb (31) < -79.9);
    }
}

TEST_CASE ("the DC blocker takes away an offset and leaves the lows alone", "[dsp][filter]")
{
    DcBlocker blocker;
    blocker.prepare (48000);
    const auto tone = sine (30, 0.5f, 48000, 5 * 48000);
    std::vector<float> output;

    for (float x : tone.left)
        output.push_back ((float) blocker.process (x + 0.3));

    const std::vector<float> settled (output.begin() + 48000, output.end());
    double mean = 0;

    for (float x : settled)
        mean += x / (double) settled.size();

    CHECK (std::abs (mean) < 1.0e-6);
    CHECK (levelAt (settled, 30, 48000) == Approx (-6.02 - 0.12).margin (0.02));
}
