#include "EngineTests.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <algorithm>

using namespace spritz;
using namespace spritz::engine;
using namespace spritz::engine::test;
using Catch::Approx;

namespace
{
DeckMedia media (AssetRef asset, double bpm = 120)      { return { std::move (asset), BeatGrid::steady (0, bpm), 1, 1 }; }
}

TEST_CASE ("A copied deck plays the same samples as the one it was copied from", "[engine][live]")
{
    const auto asset = musicAt (126, 900000);
    Stage stage;

    SECTION ("played by hand, off the beat")
    {
        stage.player.load (0, media (asset, 126));
        stage.send (SetKeyLock { 0, false });
        stage.send (SetRate { 0, 1.013 });
        stage.send (Play { 0 });
        stage.run (64 * 333);
        stage.send (SetLoop { 0, 4, 4, true });
    }
    SECTION ("played by the plan")
    {
        stage.player.publish (planOf ({ { .asset = asset, .trackBpm = 126 } }, { { 0, 124, false } }));
    }

    stage.run (64 * 400);
    stage.player.load (1, media (asset, 126));
    stage.send (SetKeyLock { 1, false });
    stage.send (CopyDeck { 1, 0 });
    stage.run (64 * 1200);

    CHECK (stage.state (1).beat == Approx (stage.state (0).beat).margin (1.0e-9));
    CHECK (stage.state (1).loopBeats == stage.state (0).loopBeats);
    float worst = 0;
    for (auto i = stage.left (0).size() - 64 * 1100; i < stage.left (0).size(); ++i)
        worst = std::max (worst, std::abs (stage.left (0)[i] - stage.left (1)[i]));
    CHECK (worst < 1.0e-4f);
}

TEST_CASE ("The set takes over the beats and the tempo of a deck without moving any sound", "[engine][live]")
{
    Stage stage, untouched;
    for (auto* s : { &stage, &untouched })
    {
        s->player.load (0, media (musicAt (126, 300000), 126));
        s->send (SetRate { 0, 1.02 });
        s->send (Play { 0 });
        s->run (64 * 555);
    }
    stage.send (AlignSet { 0 });
    stage.send (SetSync { 0, true, true, 1 });
    for (auto* s : { &stage, &untouched }) s->run (64 * 1500);

    Snapshot now;
    stage.player.describe (now);
    CHECK (now.bpm == Approx (126 * 1.02).margin (1.0e-9));
    CHECK (now.beat == Approx (stage.state (0).beat).margin (1.0e-6));
    CHECK (stage.state (0).locksPhase);

    float worst = 0;
    for (std::size_t i = 0; i < stage.left (0).size(); ++i) worst = std::max (worst, std::abs (stage.left (0)[i] - untouched.left (0)[i]));
    CHECK (worst < 1.0e-4f);
}

TEST_CASE ("A spinback throws the track backward and comes to a stop", "[engine][live]")
{
    Stage stage;
    stage.player.load (0, media (sineAt (300, 0.5, 900000)));
    stage.send (Play { 0 });
    stage.run (64 * 4000);
    const double before = stage.state (0).sourceSeconds;
    stage.send (Stop { 0, 1.0f, -4.0f });
    stage.run (64 * 700);

    CHECK_FALSE (stage.state (0).isPlaying);
    CHECK (stage.state (0).rate == 0);
    CHECK (stage.state (0).sourceSeconds == Approx (before - 2).margin (0.02));
}

TEST_CASE ("Slip that was switched on while the deck stood still begins with playing", "[engine][live]")
{
    Stage stage;
    stage.player.load (0, media (sineAt (300, 0.5, 900000)));
    stage.send (SetSlip { 0, true });
    stage.send (Play { 0 });
    stage.run (64 * 500);
    stage.send (SetLoop { 0, 1, 0.5, true });
    stage.run (64 * 1500);
    stage.send (SetLoop { 0, 0, 0, false });
    stage.run (64);
    CHECK (stage.state (0).isPlaying);
    CHECK (stage.state (0).sourceSeconds == Approx (64 * 2001 / rate).margin (1.0e-6));
}
