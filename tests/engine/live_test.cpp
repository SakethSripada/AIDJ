#include "ClickDetector.h"
#include "EngineTests.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz;
using namespace spritz::engine;
using namespace spritz::engine::test;
using Catch::Approx;

namespace
{
constexpr double beat120 = rate / 2;

DeckMedia media (AssetRef asset, double bpm = 120, std::uint64_t id = 1)    { return { std::move (asset), BeatGrid::steady (0, bpm), id, 1 }; }

double toBeat (double beats)                            { return beats - std::round (beats); }

/** A deck on its own that follows the set and is locked to it. */
void playLocked (Stage& stage, AssetRef asset, double bpm = 120, bool keyLock = false)
{
    stage.player.load (0, media (std::move (asset), bpm));
    stage.send (SetKeyLock { 0, keyLock });
    stage.send (SetSync { 0, true, true, 1 });
    stage.send (Play { 0 });
}
}

TEST_CASE ("A loaded deck starts at once, plays, and stops with a short fade", "[engine][live]")
{
    Stage stage;
    stage.player.load (0, media (sineAt (500, 0.5, 400000)));
    stage.send (SetKeyLock { 0, false });
    stage.run (640);
    CHECK (stage.state (0).isLoaded);
    CHECK (stage.state (0).isTaken);
    CHECK_FALSE (stage.state (0).isPlaying);

    stage.send (Play { 0 });
    stage.run (64 * 200);
    CHECK (stage.state (0).isPlaying);
    CHECK (stage.state (0).sourceSeconds == Approx (64 * 200 / rate).margin (1.0e-6));

    stage.send (Stop { 0, 0 });
    stage.run (64 * 20);
    CHECK_FALSE (stage.state (0).isPlaying);

    const auto& x = stage.left (0);
    CHECK (levelOf (x, 640 + 100, 640 + 64 * 200) == Approx (-9.03).margin (0.1));
    CHECK (levelOf (x, 640 + 64 * 200 + 200, x.size()) < -150);
    CHECK (loudestClick (x, 740, x.size()).level < -60);
}

TEST_CASE ("A brake slows down to a standstill in its time", "[engine][live]")
{
    Stage stage;
    stage.player.load (0, media (sineAt (500, 0.5, 400000)));
    stage.send (Play { 0 });
    stage.run (64 * 300);
    const double before = stage.state (0).sourceSeconds;

    stage.send (Stop { 0, 1.0f });
    stage.run ((Frame) (0.5 * rate) / 64 * 64);
    CHECK (stage.state (0).rate == Approx (0.5).margin (0.02));
    stage.run ((Frame) (0.6 * rate) / 64 * 64);
    CHECK_FALSE (stage.state (0).isPlaying);
    CHECK (stage.state (0).sourceSeconds - before == Approx (0.5).margin (0.01));
}

TEST_CASE ("A deck that was pressed late plays in phase with the set", "[engine][live]")
{
    Stage stage;
    stage.player.publish (planOf ({ { .deck = 1, .asset = clicksAt (0, beat120, 900000), .id = 9 } }));
    stage.run (64 * 700);

    playLocked (stage, clicksAt (0, 60 * rate / 126, 900000), 126);
    stage.run (64 * 4000);

    const auto mine = clicksIn (stage.left (0), 64 * 710);
    REQUIRE (mine.size() > 8);
    for (const double at : mine) CHECK (std::abs (toBeat (at / beat120)) * beat120 < 1.0);
}

TEST_CASE ("A jump that keeps the phase lands in time however late it comes", "[engine][live]")
{
    for (const int lateness : { 64 * 100, 64 * 333, 64 * 477 })
    {
        for (const bool keyLock : { false, true })
        {
            Stage stage;
            playLocked (stage, clicksAt (0, beat120, 2000000), 120, keyLock);
            stage.run (64 * 1000 + lateness);
            const double before = stage.state (0).beat;

            stage.send (Jump { 0, 32, 1, before });
            stage.run (64);
            CHECK (toBeat (stage.state (0).beat - before - 64 / beat120) == Approx (0).margin (1.0e-6));
            CHECK (std::abs (stage.state (0).beat - 32) <= 0.51);

            stage.run (64 * 1500);
            const auto clicks = clicksIn (stage.left (0), (std::size_t) (64 * 1000 + lateness + 1000));
            REQUIRE (clicks.size() >= 3);
            for (const double at : clicks) CHECK (std::abs (toBeat (at / beat120)) * beat120 < 22);
        }
    }
}

TEST_CASE ("Two cues pressed at almost the same time both land in time", "[engine][live]")
{
    Stage stage;
    playLocked (stage, clicksAt (0, beat120, 2000000));
    stage.run (64 * 1000);
    const double heard = stage.state (0).beat;
    stage.send (Jump { 0, 32, 1, heard });
    stage.send (Jump { 0, 16, 1, heard });
    stage.run (64);
    CHECK (std::abs (stage.state (0).beat - 16) < 1.01);
    CHECK (toBeat (stage.state (0).beat - (double) stage.player.position() / beat120) == Approx (0).margin (1.0e-6));
}

TEST_CASE ("Jumping to a cue sounds with full level within two milliseconds, also with key lock", "[engine][live]")
{
    for (const bool keyLock : { false, true })
    {
        Stage stage;
        stage.player.load (0, media (sineAt (500, 0.5, 900000)));
        stage.send (SetKeyLock { 0, keyLock });
        stage.send (SetRate { 0, 1.05 });
        stage.send (Play { 0 });
        stage.run (64 * 400);
        stage.send (Jump { 0, 16, 0, 0 });
        stage.run (64 * 400);

        const auto& x = stage.left (0);
        const std::size_t jump = 64 * 400;
        CHECK (levelOf (x, jump + 88, jump + 600) > -11);
        for (std::size_t i = jump + 400; i + 441 < x.size(); i += 441) REQUIRE (levelOf (x, i, i + 441) > -14);
        CHECK (loudestClick (x, 1000, x.size()).level < -45);
    }
}

TEST_CASE ("A bend of four percent for a second moves the track by 40 milliseconds", "[engine][live]")
{
    for (const bool follows : { true, false })
    {
        Stage stage;
        stage.player.load (0, media (sineAt (200, 0.5, 900000)));
        if (follows) stage.send (SetSync { 0, true, true, 1 });
        stage.send (Play { 0 });
        stage.run (64 * 100);

        const double before = stage.state (0).sourceSeconds;
        stage.send (Bend { 0, 0.04f });
        stage.run (64 * 689);
        stage.send (Bend { 0, 0 });
        stage.run (64 * 300);
        const double extra = stage.state (0).sourceSeconds - before - 64 * 989 / rate;
        CHECK (extra * 1000 == Approx (40).margin (1));
        CHECK (stage.state (0).rate == Approx (1).margin (1.0e-6));
    }
}

TEST_CASE ("A nudge moves the phase and it stays there", "[engine][live]")
{
    Stage stage;
    playLocked (stage, clicksAt (0, beat120, 900000));
    stage.run (64 * 200);
    stage.send (Nudge { 0, 0.05f });
    stage.run (64 * 2500);
    CHECK (stage.state (0).phaseOffset == Approx (0.05).margin (1.0e-6));
    CHECK (toBeat (stage.state (0).beat - (double) stage.player.position() / beat120) == Approx (0.05).margin (1.0e-6));

    // Asking for sync again takes it back.
    stage.send (SetSync { 0, true, true, 1 });
    stage.run (64);
    CHECK (toBeat (stage.state (0).beat - (double) stage.player.position() / beat120) == Approx (0).margin (1.0e-6));
}

TEST_CASE ("Loops go round on the beat, are halved in time, and let go without a jump", "[engine][live]")
{
    Stage stage;
    playLocked (stage, clicksAt (0, beat120, 2000000));
    stage.run (64 * 1800);                              // beat 5.2
    stage.send (SetLoop { 0, 4, 4, true });
    stage.run (64 * 4000);
    CHECK (stage.state (0).loopBeats == 4);
    CHECK (stage.state (0).beat >= 4);
    CHECK (stage.state (0).beat < 8);

    // Halved while in the second half: the playhead goes to the same place in the first.
    while (stage.state (0).beat < 6.5) stage.run (64);
    const double before = stage.state (0).beat;
    stage.send (SetLoop { 0, 4, 2, true });
    stage.run (64);
    CHECK (stage.state (0).beat == Approx (before - 2 + 64 / beat120).margin (1.0e-6));

    stage.run (64 * 3000);
    const double inside = stage.state (0).beat;
    stage.send (SetLoop { 0, 0, 0, false });
    stage.run (64);
    CHECK (stage.state (0).beat == Approx (inside + 64 / beat120).margin (1.0e-6));
    stage.run (64 * 1500);
    CHECK (stage.state (0).beat == Approx (inside + 64 * 1501 / beat120).margin (1.0e-6));

    for (const double at : clicksIn (stage.left (0), 100)) CHECK (std::abs (toBeat (at / beat120)) * beat120 < 1.0);
}

TEST_CASE ("A jump by beats takes the loop along", "[engine][live]")
{
    Stage stage;
    playLocked (stage, clicksAt (0, beat120, 2000000));
    stage.run (64 * 700);
    stage.send (SetLoop { 0, 0, 4, true });
    stage.run (64 * 100);
    const double before = stage.state (0).beat;
    stage.send (JumpBy { 0, 8 });
    stage.run (64);
    CHECK (stage.state (0).loopStart == Approx (8));
    CHECK (stage.state (0).beat == Approx (before + 8 + 64 / beat120).margin (1.0e-6));
}

TEST_CASE ("With slip on, the track goes on underneath", "[engine][live]")
{
    Stage stage;
    playLocked (stage, clicksAt (0, beat120, 2000000));
    stage.run (64 * 700);
    stage.send (SetSlip { 0, true });

    SECTION ("a loop")
    {
        stage.send (SetLoop { 0, 2, 0.5, true });
        stage.run (64 * 1500);
        CHECK (stage.state (0).beat < 2.51);
        CHECK (stage.state (0).slipBeat == Approx (64 * 2200 / beat120).margin (1.0e-6));
        stage.send (SetLoop { 0, 0, 0, false });
    }
    SECTION ("a scratch")
    {
        stage.send (Scratch { 0, -1.5f });
        stage.run (64 * 300);
        stage.send (Scratch { 0, 2 });
        stage.run (64 * 1200);
        stage.send (EndScratch { 0 });
    }
    SECTION ("a jump")
    {
        stage.send (Jump { 0, 20, 0, 0 });
        stage.run (64 * 1500);
        stage.send (SetSlip { 0, false });
    }

    stage.run (64);
    CHECK (stage.state (0).beat == Approx (64 * 2201 / beat120).margin (1.0e-6));
}

TEST_CASE ("After a scratch a locked deck comes back in phase, and a free one goes on where the hand let go", "[engine][live]")
{
    for (const bool locked : { true, false })
    {
        Stage stage;
        stage.player.load (0, media (clicksAt (0, beat120, 2000000)));
        if (locked) stage.send (SetSync { 0, true, true, 1 });
        stage.send (Play { 0 });
        stage.run (64 * 1000);
        for (int i = 0; i < 60; ++i)
        {
            stage.send (Scratch { 0, (float) (2.3 * std::sin (i * 0.4)) });
            stage.run (64 * 3);
        }
        const double held = stage.state (0).beat;
        CHECK (stage.state (0).isScratching);
        stage.send (EndScratch { 0 });
        stage.run (64);

        const double now = stage.state (0).beat;
        CHECK (std::abs (now - held) < (locked ? 0.51 : 0.02));
        if (locked) CHECK (toBeat (now - (double) stage.player.position() / beat120) == Approx (0).margin (1.0e-6));
        stage.run (64 * 200);
        CHECK (stage.state (0).rate == Approx (1).margin (1.0e-6));
    }
}

TEST_CASE ("Hands take a deck in the middle of a plan without a trace, and give it back", "[engine][live]")
{
    for (const auto pitch : { Pitch::vinyl, Pitch::keyLocked })
    {
        const auto plan = planOf ({ { .asset = musicAt (124, 1500000), .trackBpm = 124, .endBeat = 60, .pitch = pitch } }, { { 0, 122, true }, { 64, 127, false } });
        Stage planned, taken;
        planned.player.publish (plan);
        taken.player.publish (plan);
        planned.run (64 * 4500);
        taken.run (64 * 1500);
        taken.send (TakeDeck { 0 });
        taken.run (64 * 1500);
        CHECK (taken.state (0).isTaken);
        CHECK (taken.state (0).locksPhase);

        double worst = 0;
        for (std::size_t i = 0; i < 64 * 3000; ++i) worst = std::max (worst, (double) std::abs (planned.left (0)[i] - taken.left (0)[i]));
        CHECK (worst < 0.001);

        taken.send (ReturnDeck { 0, 0.1f });
        taken.run (64 * 1500);
        CHECK_FALSE (taken.state (0).isTaken);
        CHECK (taken.state (0).sourceSeconds == Approx (planned.state (0).sourceSeconds).margin (1.0e-6));
        CHECK (levelOf (taken.left (0), 64 * 3000, 64 * 3200) == Approx (levelOf (planned.left (0), 64 * 3000, 64 * 3200)).margin (2));
    }
}

TEST_CASE ("A taken deck tells that its track is over", "[engine][live]")
{
    Stage stage;
    stage.player.load (0, media (sineAt (300, 0.5, 30000)));
    stage.send (Play { 0 });
    stage.run (64 * 600);
    CHECK (stage.count (Event::Kind::deckEnded) == 1);
    CHECK_FALSE (stage.state (0).isPlaying);
}

TEST_CASE ("Better sound of the same track takes over while it plays", "[engine][live]")
{
    // The second is the first in four parts, so that nothing at all should be heard.
    const auto one = musicAt (120, 900000, 1), four = musicAt (120, 900000, 4);
    for (const bool keyLock : { false, true })
    {
        Stage stage, reference;
        for (auto* s : { &stage, &reference })
        {
            s->player.load (0, media (one));
            s->send (SetKeyLock { 0, keyLock });
            s->send (Play { 0 });
            s->run (64 * 500);
        }
        stage.player.replaceAsset (1, four);
        stage.run (64 * 500);
        reference.run (64 * 500);

        double worst = 0;
        for (std::size_t i = 0; i < stage.left (0).size(); ++i) worst = std::max (worst, (double) std::abs (stage.left (0)[i] - reference.left (0)[i]));
        CHECK (worst < (keyLock ? 0.2 : 0.001));
        CHECK (levelOf (stage.left (0), 64 * 500, 64 * 700) == Approx (levelOf (reference.left (0), 64 * 500, 64 * 700)).margin (0.7));
    }
}
