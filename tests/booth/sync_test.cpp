#include "BoothStage.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

using namespace spritz;
using namespace spritz::booth;
using namespace spritz::booth::test;
using Catch::Approx;
using Sync = DeckStatus::Sync;

namespace
{
constexpr double exactly = 1.0e-6, halfMillisecond = 0.0005 * rate;

TrackSpec at (TrackId id, double bpm)
{
    TrackSpec s;
    s.id = id;
    s.bpm = bpm;
    return s;
}

void load (BoothStage& s, int deck, double bpm, bool plays = true)
{
    s.load (deck, at (deck + 1, bpm));
    s.tap (deck, Button::keyLock);
    if (plays) s.tap (deck, Button::play);
    s.run (0.5);
}

double bpm (const BoothStage& s)                        { return s.engine.snapshot().bpm; }
}

TEST_CASE ("The first track plays at its own tempo and the next ones follow it", "[booth][sync]")
{
    BoothStage s;
    load (s, 0, 126);
    CHECK (bpm (s) == Approx (126));
    CHECK (s.deck (0).rate == Approx (1).margin (1.0e-9));
    load (s, 1, 128);
    CHECK (bpm (s) == Approx (126));
    CHECK (s.deck (1).rate == Approx (126.0 / 128).margin (1.0e-9));
    const Frame from = s.now();
    s.run (4);
    CHECK (worstDistance (s, 0, 1, from) < halfMillisecond);

    // When everything has stopped, a new track is the first again.
    s.tap (0, Button::play);
    s.tap (1, Button::play);
    load (s, 2, 98);
    CHECK (bpm (s) == Approx (98));
    // One that has played goes on at the tempo that it had.
    s.tap (2, Button::play);
    s.run (0.1);
    s.tap (1, Button::play);
    s.run (0.1);
    CHECK (bpm (s) == Approx (98));
}

TEST_CASE ("Half and double time", "[booth][sync]")
{
    struct Row { double track, set, beatsPerBeat; };

    for (const auto& row : { Row { 174, 87, 2 }, Row { 87, 174, 0.5 }, Row { 100, 140, 1 }, Row { 98, 140, 0.5 }, Row { 128, 124, 1 } })
    {
        CAPTURE (row.track, row.set);
        BoothStage s;
        load (s, 0, row.set);
        load (s, 1, row.track);
        CHECK (s.deck (1).rate == Approx (row.set * row.beatsPerBeat / row.track).margin (1.0e-9));
        CHECK (s.booth.status (1).sync == Sync::beat);

        // Moving the tempo over the border doesn't switch it while both play.
        s.booth.setTempoRange (0, 1);
        s.booth.setTempo (0, 1.44);
        s.run (0.2);
        CHECK (bpm (s) == Approx (row.set * 1.44));
        CHECK (s.deck (1).rate == Approx (1.44 * row.set * row.beatsPerBeat / row.track).margin (1.0e-6));
    }
}

TEST_CASE ("SYNC on and off", "[booth][sync]")
{
    BoothStage s;
    auto& b = s.booth;
    load (s, 0, 124);
    load (s, 1, 128);

    b.press (1, Button::sync);
    b.release (1, Button::sync);
    s.run (0.2);
    CHECK (b.status (1).sync == Sync::off);
    CHECK (s.deck (1).rate == Approx (0.96875).margin (1.0e-9));
    CHECK (b.status (1).tempo == Approx (0.96875).margin (1.0e-9));

    // On its own fader it leaves the others alone.
    b.setTempo (1, 1.02);
    s.run (1);
    CHECK (s.deck (1).rate == Approx (1.02).margin (1.0e-9));
    CHECK (s.deck (0).rate == Approx (1).margin (1.0e-9));

    // Again: in time at once.
    s.tap (1, Button::sync);
    s.runFrames (blockFrames);
    const Frame from = s.now();
    s.run (3);
    CHECK (worstDistance (s, 0, 1, from) < halfMillisecond);

    // Once, without staying in sync.
    s.tap (1, Button::sync);
    b.setTempo (1, 1.05);
    s.run (1.3);
    s.tap (1, Button::sync, 1);
    s.run (0.1);
    CHECK (b.status (1).sync == Sync::off);
    CHECK (s.deck (1).rate == Approx (0.96875).margin (1.0e-9));
    const Frame matched = s.now();
    s.run (3);
    CHECK (worstDistance (s, 0, 1, matched) < halfMillisecond);

    // The tempo only.
    s.tap (1, Button::sync, 2);
    s.run (0.1);
    CHECK (b.status (1).sync == Sync::tempo);

    auto unknown = at (9, 120);
    unknown.hasGrid = false;
    s.load (2, unknown);
    CHECK_FALSE (b.press (2, Button::sync));
    CHECK_FALSE (b.status (2).notice.empty());
}

TEST_CASE ("SYNC goes by a deck that is heard, even if that one doesn't follow", "[booth][sync]")
{
    BoothStage s;
    load (s, 0, 126);
    s.tap (0, Button::sync);
    s.booth.setTempo (0, 1.03);
    s.run (1.234);
    load (s, 1, 128, false);
    s.tap (1, Button::play);
    s.run (0.1);
    CHECK (s.deck (0).rate == Approx (1.03).margin (1.0e-9));
    CHECK (s.deck (1).rate == Approx (1.03 * 126 / 128).margin (1.0e-9));
    const Frame from = s.now();
    s.run (4);
    CHECK (worstDistance (s, 0, 1, from) < halfMillisecond);

    // Switching it on for the one that plays doesn't change how it plays.
    s.tap (1, Button::play);
    s.run (0.2);
    const double before = s.seconds (0);
    s.tap (0, Button::sync);
    s.runFrames (blockFrames);
    CHECK (s.seconds (0) == Approx (before + 1.03 * blockFrames / rate).margin (exactly));
    CHECK (s.booth.status (0).sync == Sync::beat);
}

TEST_CASE ("What happens to one deck doesn't change the tempo of another", "[booth][sync]")
{
    BoothStage s;
    load (s, 0, 126);
    load (s, 1, 126);
    s.run (1);
    CHECK (s.booth.status (0).givesTempo);
    const double before = s.deck (1).rate;
    const auto stays = [&] { s.run (0.3); CHECK (s.deck (1).rate == Approx (before).margin (1.0e-9)); CHECK (bpm (s) == Approx (126)); };

    s.booth.scratch (0, -2);
    stays();
    s.booth.endScratch (0);
    s.booth.nudge (0, 0.1);
    stays();
    s.booth.set (engine::deckParam (0, engine::DeckParam::fader), 0);
    stays();
    CHECK (s.booth.status (1).givesTempo);              // the other one isn't heard any more
    s.tap (0, Button::play);
    stays();
    s.booth.eject (0);
    stays();
    s.load (0, at (5, 100));
    stays();

    s.booth.set (engine::deckParam (0, engine::DeckParam::fader), 1);
    s.tap (0, Button::play);
    stays();
    s.booth.giveTempo (0);
    stays();
    CHECK (s.booth.status (0).givesTempo);
    s.tap (0, Button::play);
    stays();
    CHECK (s.booth.status (1).givesTempo);
}

TEST_CASE ("The tempo fader of a deck in sync moves all of them, in time", "[booth][sync]")
{
    BoothStage s;
    load (s, 0, 124);
    load (s, 1, 128);
    load (s, 2, 120);
    const Frame from = s.now();

    for (int i = 0; i < 170; ++i)
    {
        s.booth.setTempo (1, 124.0 / 128 * (1 + 0.04 * std::sin (i * 0.04)));
        s.runFrames (blockFrames);
    }
    CHECK (worstDistance (s, 0, 1, from) < halfMillisecond);
    CHECK (worstDistance (s, 0, 2, from) < halfMillisecond);
}

TEST_CASE ("Tempo ranges change the fader and not the tempo", "[booth][sync]")
{
    BoothStage s;
    load (s, 0, 120);
    s.tap (0, Button::sync);
    s.booth.setTempo (0, 1.06);
    s.run (0.1);
    s.booth.setTempoRange (0, 0.16f);
    s.run (0.1);
    CHECK (s.deck (0).rate == Approx (1.06).margin (1.0e-9));
    CHECK (s.booth.status (0).tempoRange == 0.16f);
    s.booth.setTempo (0, 1.3);
    CHECK (s.booth.status (0).tempo == Approx (1.16).margin (1.0e-6));
    // A narrower range leaves it where it is, and then only lets it back in.
    s.booth.setTempoRange (0, 0.08f);
    s.run (0.1);
    CHECK (s.deck (0).rate == Approx (1.16).margin (1.0e-6));
    s.booth.setTempo (0, 1.10);
    CHECK (s.booth.status (0).tempo == Approx (1.10).margin (1.0e-6));
    s.booth.setTempo (0, 1.12);
    CHECK (s.booth.status (0).tempo == Approx (1.10).margin (1.0e-6));
}

TEST_CASE ("Bends come back to the bit, and what they moved stays", "[booth][sync]")
{
    BoothStage s;
    load (s, 0, 120);
    load (s, 1, 120);
    s.run (1);
    const double rateBefore = s.deck (1).rate;

    s.booth.press (1, Button::bendUp);
    s.run (1);
    s.booth.release (1, Button::bendUp);
    s.run (0.2);
    CHECK (s.deck (1).rate == Approx (rateBefore).margin (1.0e-12));
    CHECK (s.deck (1).phaseOffset / 2 * 1000 == Approx (40).margin (1));
    const double offset = s.deck (1).phaseOffset;
    s.run (20);
    CHECK (s.deck (1).phaseOffset == offset);

    // Both directions cancel, the fine one is a quarter, and two inputs on one button are one.
    s.booth.press (1, Button::bendUp);
    s.booth.press (1, Button::bendDown);
    s.run (0.5);
    CHECK (s.deck (1).rate == Approx (rateBefore).margin (1.0e-9));
    s.booth.release (1, Button::bendDown);
    s.booth.press (1, Button::bendUp, 0, Hand::person);
    s.booth.press (1, Button::bendUp, 1);
    s.run (0.5);
    CHECK (s.deck (1).rate == Approx (rateBefore * 1.05).margin (1.0e-6));
    s.booth.releaseAll();
    s.run (0.5);
    CHECK (s.deck (1).rate == Approx (rateBefore).margin (1.0e-9));

    // Off and on again takes it back.
    s.tap (1, Button::sync);
    s.tap (1, Button::sync);
    s.run (0.2);
    CHECK (s.deck (1).phaseOffset == 0);

    // A deck that is alone has nothing to be off from.
    s.booth.nudge (1, 0.05);
    s.run (0.5);
    s.tap (0, Button::play);
    const double alone = s.seconds (1);
    s.run (0.5);
    CHECK (s.deck (1).phaseOffset == 0);
    CHECK (s.deck (1).locksPhase);
    CHECK (s.seconds (1) == Approx (alone + 0.5).margin (0.007));
}
