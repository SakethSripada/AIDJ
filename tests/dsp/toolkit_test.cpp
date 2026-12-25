#include "dsp/control/Smoother.h"
#include "dsp/delay/DelayLine.h"
#include "dsp/filter/Svf.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz::dsp;
using Catch::Approx;

TEST_CASE ("smoothers arrive exactly at their target", "[dsp]")
{
    LinearSmoother gain;
    gain.prepare (1000, 0.01);
    gain.snap (0.0f);
    gain.setTarget (1.0f);
    float previous = 0;

    for (int i = 0; i < 10; ++i)
    {
        const float value = gain.next();
        CHECK (value > previous);
        previous = value;
    }

    CHECK (gain.next() == 1.0f);
    CHECK (! gain.isMoving());

    FrequencySmoother frequency;
    frequency.prepare (1000, 0.01);
    frequency.snap (100.0f);
    frequency.setTarget (1000.0f);

    for (int i = 0; i < 1000; ++i)
        frequency.next();

    CHECK (frequency.next() == Approx (1000.0f).epsilon (1.0e-4));
    CHECK (! frequency.isMoving());
}

TEST_CASE ("the delay line reads whole and fractional delays", "[dsp]")
{
    DelayLine line;
    line.prepare (100);

    for (int i = 0; i < 1000; ++i)
        line.push ((float) i);

    CHECK (line.read (0) == 999.0f);
    CHECK (line.read (100) == 899.0f);
    CHECK (line.read (10.25) == Approx (988.75f));
}

TEST_CASE ("the state variable filter has the expected response", "[dsp]")
{
    const auto gainAt = [] (const Svf::Coefficients& c, double hz)
    {
        Svf filter;
        double peak = 0;

        for (int i = 0; i < 48000; ++i)
        {
            const double y = filter.process (std::sin (twoPi * hz * i / 48000.0), c);
            if (i > 24000)
                peak = std::max (peak, std::abs (y));
        }

        return 20.0 * std::log10 (peak);
    };

    const double flat = std::sqrt (0.5);
    CHECK (gainAt (Svf::Coefficients::lowPass (1000, flat, 48000), 50) == Approx (0.0).margin (0.05));
    CHECK (gainAt (Svf::Coefficients::lowPass (1000, flat, 48000), 1000) == Approx (-3.01).margin (0.05));
    CHECK (gainAt (Svf::Coefficients::highPass (1000, flat, 48000), 1000) == Approx (-3.01).margin (0.05));
    CHECK (gainAt (Svf::Coefficients::bandPass (1000, 5.0, 48000), 1000) == Approx (0.0).margin (0.05));
}
