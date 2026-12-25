#include "Songs.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz;
using namespace spritz::analysis;
using Catch::Approx;

TEST_CASE ("An analysis fills in everything a mix needs, without any model", "[analyze]")
{
    const Song song ({ .bpm = 125, .start = 0.5, .bars = 48 });
    double last = 0;
    bool goesUp = true;
    const auto found = analyze (song.audio, {}, nullptr, [&] (double done) { goesUp = goesUp && done >= last && done <= 1; last = done; return true; });

    REQUIRE (found);
    CHECK (goesUp);
    CHECK (last > 0.5);
    CHECK (found->seconds == Approx (song.audio.frames() / 44100.0));
    CHECK (found->audibleStart == Approx (0.5).margin (0.01));
    CHECK (found->grid.bpm() == Approx (125).epsilon (1.0e-9));
    CHECK (std::abs (found->grid.secondsAt (0) - 0.5) < 0.0005);
    CHECK (found->gridConfidence > 0.7f);
    CHECK (found->bars == 48);
    CHECK (found->key);
    CHECK (found->loudness >= found->integratedLoudness);
    CHECK (found->truePeak > -20);
}

TEST_CASE ("An analysis stops when it is asked to", "[analyze]")
{
    const Song song ({ .bars = 16 });
    int calls = 0;
    CHECK (! analyze (song.audio, {}, nullptr, [&] (double) { return ++calls < 2; }));
    CHECK (calls == 2);
}

TEST_CASE ("Sounds that are no songs are analyzed without inventing anything", "[analyze]")
{
    CHECK (! analyze (Audio {}, {}));

    Audio silence;
    for (auto& channel : silence.channels) channel.assign (44100 * 20, 0.0f);
    const auto nothing = analyze (silence, {});
    REQUIRE (nothing);
    CHECK (! nothing->grid.isValid());
    CHECK (! nothing->key);
    CHECK (nothing->gridConfidence == 0);

    for (std::size_t length : { 1u, 100u, 5000u, 44100u })
    {
        Audio click;
        for (auto& channel : click.channels) { channel.assign (length, 0.0f); channel[length / 2] = 0.5f; }
        const auto found = analyze (click, {});
        REQUIRE (found);
        CHECK (found->gridConfidence < 0.6f);
    }
}
