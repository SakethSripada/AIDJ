#include "DeviceTests.h"
#include "dsp/core/Math.h"
#include "dsp/dynamics/LoudnessMeter.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace spritz::dsp;
using namespace spritz::dsp::test;
using Catch::Approx;

namespace
{
struct Segment
{
    double decibels, seconds;
};

/** Plays 1 kHz stereo sines, which is how EBU Tech 3341 and 3342 define their synthetic tests. */
void play (LoudnessMeter& meter, double rate, std::initializer_list<Segment> segments)
{
    meter.prepare (rate);

    for (auto& s : segments)
    {
        const auto audio = sine (1000, dbToGain ((float) s.decibels), rate, (std::size_t) (s.seconds * rate));

        for (std::size_t start = 0; start < audio.size(); start += 512)
            meter.process (audio.left.data() + start, audio.right.data() + start, (int) std::min<std::size_t> (512, audio.size() - start));
    }
}
}

TEST_CASE ("loudness: EBU Tech 3341 minimum requirements", "[loudness]")
{
    const double rate = GENERATE (44100.0, 48000.0, 96000.0);
    LoudnessMeter meter;

    play (meter, rate, { { -23, 20 } });
    CHECK (meter.momentary() == Approx (-23.0).margin (0.1));
    CHECK (meter.shortTerm() == Approx (-23.0).margin (0.1));
    CHECK (meter.integrated() == Approx (-23.0).margin (0.1));

    play (meter, rate, { { -33, 20 } });
    CHECK (meter.integrated() == Approx (-33.0).margin (0.1));

    play (meter, rate, { { -36, 10 }, { -23, 60 }, { -36, 10 } });
    CHECK (meter.integrated() == Approx (-23.0).margin (0.1));

    play (meter, rate, { { -72, 10 }, { -36, 10 }, { -23, 60 }, { -36, 10 }, { -72, 10 } });
    CHECK (meter.integrated() == Approx (-23.0).margin (0.1));

    play (meter, rate, { { -26, 20 }, { -20, 20.1 }, { -26, 20 } });
    CHECK (meter.integrated() == Approx (-23.0).margin (0.1));
}

TEST_CASE ("loudness: EBU Tech 3342 loudness range", "[loudness]")
{
    LoudnessMeter meter;
    play (meter, 48000, { { -20, 20 }, { -30, 20 } });
    CHECK (meter.range() == Approx (10.0).margin (1.0));
    play (meter, 48000, { { -20, 20 }, { -15, 20 } });
    CHECK (meter.range() == Approx (5.0).margin (1.0));
    play (meter, 48000, { { -40, 20 }, { -20, 20 } });
    CHECK (meter.range() == Approx (20.0).margin (1.0));
    play (meter, 48000, { { -50, 20 }, { -35, 20 }, { -20, 20 }, { -35, 20 }, { -50, 20 } });
    CHECK (meter.range() == Approx (15.0).margin (1.0));
}
