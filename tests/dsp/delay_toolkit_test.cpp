#include "DeviceTests.h"
#include "dsp/control/RandomLfo.h"
#include "dsp/control/TempoSync.h"
#include "dsp/delay/DelayTime.h"
#include "dsp/delay/SincDelayLine.h"
#include "dsp/nonlinear/LoopSaturator.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz::dsp;
using Catch::Approx;

TEST_CASE ("note lengths convert to beats", "[dsp]")
{
    CHECK (noteLengthBeats (noteLengthIndex ("1/64")) == Approx (1.0 / 16.0));
    CHECK (noteLengthBeats (noteLengthIndex ("1/8D")) == Approx (0.75));
    CHECK (noteLengthBeats (noteLengthIndex ("1/4T")) == Approx (2.0 / 3.0));
    CHECK (noteLengthBeats (noteLengthIndex ("2/1")) == Approx (8.0));
    CHECK (samplesPerBeat (120, 48000) == Approx (24000));
    CHECK (samplesPerBeat (0, 48000) > 0);
}

TEST_CASE ("sinc reads are exact on samples and accurate between them", "[dsp]")
{
    SincDelayLine line;
    line.prepare (1000);
    const double hz = 15000;

    for (int i = 0; i < 5000; ++i)
        line.push ((float) std::sin (twoPi * hz * i / 48000.0));

    CHECK (line.read (100.0) == line.read (100));

    for (double delay : { 8.0, 20.25, 99.5, 501.9, 1000.0 })
    {
        INFO (delay);
        CHECK (line.read (delay) == Approx (std::sin (twoPi * hz * (4999 - delay) / 48000.0)).margin (0.002));
    }
}

TEST_CASE ("reading faster than real time does not alias", "[dsp]")
{
    // A 20 kHz tone read at double speed would come out at 8 kHz.
    const auto& table = FixedSincTable<32>::shared();
    std::vector<float> input (40000), output;

    for (std::size_t i = 0; i < input.size(); ++i)
        input[i] = (float) std::sin (twoPi * 20000.0 * (double) i / 48000.0);

    for (int i = 100; i < 19000; ++i)
        output.push_back (table.read (input.data() + 2 * i, 0.0, table.cutoffFor (2.0)));

    CHECK (test::levelAt (output, 8000, 48000) < -90.0);
}

TEST_CASE ("a delay time glides or fades to its target", "[dsp]")
{
    DelayTime time;
    time.prepare (48000, 0.03);
    time.snap (1000);
    time.setTarget (2000);

    auto taps = time.next();
    CHECK (taps.current == 1000);
    CHECK (taps.next == 2000);

    // A change during a fade waits for it to finish.
    time.setTarget (3000);
    for (int i = 0; i < 1000; ++i)
        CHECK (time.next().next == 2000);

    for (int i = 0; i < 3000; ++i)
        taps = time.next();
    CHECK (taps.current == 3000);
    CHECK (taps.currentGain == 1.0f);

    time.setChange (DelayTime::Change::glide);
    time.setGlideSeconds (0.1);
    time.setTarget (3500);
    double previous = 3000;
    for (int i = 0; i < 20000; ++i)
    {
        const double now = time.next().current;
        REQUIRE (now >= previous);
        previous = now;
    }
    CHECK (previous == 3500);
}

TEST_CASE ("the loop saturator leaves quiet sound alone and has a ceiling", "[dsp]")
{
    LoopSaturator saturator;
    CHECK (saturator.process (0.7f, 0.0f) == 0.7f);
    CHECK (saturator.process (-0.3f, 0.5f) != 0.7f);

    for (int i = 0; i < 1000; ++i)
        CHECK (std::abs (saturator.process (20.0f * std::sin (0.7f * (float) i), 0.0f)) <= 1.6001f);
}

TEST_CASE ("a random lfo repeats, stays in range and moves smoothly", "[dsp]")
{
    RandomLfo a, b;
    a.reset (5);
    b.reset (5);
    float previous = a.value();

    for (int i = 0; i < 10000; ++i)
    {
        const float x = a.advance (0.01f);
        CHECK (x == b.advance (0.01f));
        CHECK (std::abs (x) <= 1.0f);
        CHECK (std::abs (x - previous) < 0.04f);
        previous = x;
    }
}
