#include "BoothStage.h"
#include "ClickDetector.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

using namespace spritz;
using namespace spritz::booth;
using namespace spritz::booth::test;
using Catch::Approx;

namespace
{
constexpr double exactly = 1.0e-6;

/** A track of clicks at 120 that plays from beat 0 on, next to another one to compare it with. */
struct LoopStage : BoothStage
{
    explicit LoopStage (double latency = 0) : BoothStage (latency)
    {
        for (int d = 0; d < 2; ++d)
        {
            TrackSpec t;
            t.id = d + 1;
            load (d, t);
            tap (d, Button::keyLock);
        }
        tap (0, Button::play);
        tap (1, Button::play);
        runFrames (blockFrames);
        start = now();
    }

    void toBeat (int d, double b)                       { runUntil (d, b / 2); }
    /** The clicks still fall on each other. */
    bool isInTime() const                               { return worstDistance (*this, 0, 1, start + 4096) < 1; }
    double phase() const                                { return std::abs (std::remainder (beat (1) - beat (0), 1.0)); }

    Frame start = 0;
};
}

TEST_CASE ("A loop begins at the closest beat, also ahead", "[booth][loop]")
{
    struct Row { double press; int argument; double start, beats; };

    for (const auto& row : { Row { 8.94, 2, 9, 4 }, Row { 9.1, 2, 9, 4 }, Row { 9.1, 0, 9, 4 }, Row { 9.2, oneBeat, 9, 1 },
                             Row { 9.30, -1, 9.5, 0.5 }, Row { 9.30, -2, 9.25, 0.25 }, Row { 9.70, -1, 9.5, 0.5 } })
    {
        CAPTURE (row.press, row.argument);
        LoopStage s;
        s.toBeat (1, row.press);
        const double before = s.beat (1);
        s.tap (1, Button::loop, row.argument);
        s.runFrames (blockFrames);
        CHECK (s.deck (1).loopStart == Approx (row.start).margin (exactly));
        CHECK (s.deck (1).loopBeats == Approx (row.beats).margin (exactly));
        CHECK (std::abs (std::remainder (s.beat (1) - before - blockFrames / rate * 2, row.beats)) < exactly);
        s.run (4);
        CHECK (s.beat (1) < row.start + row.beats + exactly);
        // Loops of whole beats keep the clicks together, and after shorter ones they are together again.
        if (row.beats < 1)
        {
            s.run (0.13);
            if (row.press < 9.5)    s.tap (1, Button::loop, row.argument);
            else                    for (double b = row.beats; b < 1; b *= 2) s.tap (1, Button::loopDouble);
            s.start = s.now();
            s.run (3);
        }
        CHECK (s.isInTime());
    }

    LoopStage s;
    s.tap (1, Button::quantize);
    s.toBeat (1, 9.3);
    const double at = s.beat (1);
    s.tap (1, Button::loop, 2);
    s.runFrames (blockFrames);
    CHECK (s.deck (1).loopStart == Approx (at).margin (exactly));
}

TEST_CASE ("Sizes of loops: again is off, another one changes the end, and there are limits", "[booth][loop]")
{
    LoopStage s;
    auto& b = s.booth;
    s.toBeat (1, 8.1);
    s.tap (1, Button::loop, 2);
    s.run (0.5);
    s.tap (1, Button::loop, 1);
    s.runFrames (blockFrames);
    CHECK (s.deck (1).loopStart == Approx (8));
    CHECK (s.deck (1).loopBeats == Approx (2));
    CHECK (b.status (1).loopPower == 1);
    const double inside = s.beat (1);
    s.tap (1, Button::loop, 1);
    s.runFrames (blockFrames);
    CHECK (s.deck (1).loopBeats == 0);
    CHECK (s.beat (1) == Approx (inside + 2 * blockFrames / rate).margin (exactly));

    for (int i = 0; i < 12; ++i) s.tap (1, Button::loopHalve);
    CHECK (b.status (1).loopPower == -5);
    for (int i = 0; i < 20; ++i) s.tap (1, Button::loopDouble);
    CHECK (b.status (1).loopPower == 9);
    CHECK_FALSE (b.press (1, Button::loop, 9));         // 256 seconds in a track of 120
    CHECK_FALSE (b.status (1).notice.empty());
    CHECK_FALSE (b.press (1, Button::loop, 10));
    CHECK_FALSE (b.press (1, Button::loop, -6));
    s.runFrames (blockFrames);
    CHECK (s.deck (1).loopBeats == 0);
}

TEST_CASE ("Halving and doubling keep the phase", "[booth][loop]")
{
    LoopStage s;
    s.toBeat (1, 8.05);
    s.tap (1, Button::loop, 3);
    s.toBeat (1, 14.5);
    double before = s.beat (1);
    s.tap (1, Button::loopHalve);
    s.runFrames (blockFrames);
    CHECK (s.deck (1).loopBeats == Approx (4));
    CHECK (s.beat (1) == Approx (before - 4 + 2 * blockFrames / rate).margin (exactly));

    s.toBeat (1, 10.2);
    before = s.beat (1);
    s.tap (1, Button::loopDouble);
    s.runFrames (blockFrames);
    CHECK (s.deck (1).loopBeats == Approx (8));
    CHECK (s.beat (1) == Approx (before + 2 * blockFrames / rate).margin (exactly));
    s.run (6);
    CHECK (s.isInTime());

    // One that is off changes too, and nothing moves.
    s.tap (1, Button::loop, 3);
    s.runFrames (blockFrames);
    CHECK (s.deck (1).loopBeats == 0);
    before = s.beat (1);
    s.tap (1, Button::loopHalve);
    s.runFrames (blockFrames);
    CHECK (s.beat (1) == Approx (before + 2 * blockFrames / rate).margin (exactly));
    CHECK (s.booth.status (1).loopOutSeconds - s.booth.status (1).loopInSeconds == Approx (2).margin (exactly));
}

TEST_CASE ("IN and OUT set a loop that goes on in time", "[booth][loop]")
{
    for (const double latency : { 0.0, 0.03 })
    {
        CAPTURE (latency);
        LoopStage s (latency);
        auto& b = s.booth;
        CHECK_FALSE (b.press (1, Button::loopOut));     // no start yet
        b.release (1, Button::loopOut);
        s.toBeat (1, 8.07);
        s.tap (1, Button::loopIn);
        CHECK (b.status (1).loopInSeconds == Approx (4).margin (exactly));
        CHECK_FALSE (b.press (1, Button::loopOut));     // on the same beat
        b.release (1, Button::loopOut);

        s.toBeat (1, 12.12);                            // late
        const double before = s.beat (1);
        s.tap (1, Button::loopOut);
        s.runFrames (blockFrames);
        CHECK (s.deck (1).loopBeats == Approx (4).margin (exactly));
        CHECK (s.beat (1) == Approx (before - 4 + 2 * blockFrames / rate).margin (exactly));
        s.run (6);
        CHECK (s.isInTime());

        // Held, the end goes along with the track, and behind it the loop waits.
        b.press (1, Button::loopOut);
        s.run (3);
        CHECK (s.deck (1).loopBeats == 0);
        b.release (1, Button::loopOut);
        s.run (0.1);
        CHECK (s.deck (1).loopStart == Approx (8).margin (exactly));
        CHECK (s.deck (1).loopBeats >= 5);

        // A start behind the end leaves no loop.
        b.press (1, Button::loopIn);
        s.run (8);
        b.release (1, Button::loopIn);
        s.run (0.1);
        CHECK (s.deck (1).loopBeats == 0);
        CHECK (b.status (1).loopOutSeconds == -1);
        CHECK (s.isInTime());
    }
}

TEST_CASE ("RELOOP depends on where the deck is", "[booth][loop]")
{
    LoopStage s;
    auto& b = s.booth;
    CHECK_FALSE (b.press (1, Button::reloop));
    b.setLoop (1, 16, 4);
    s.runFrames (blockFrames);
    s.tap (1, Button::reloop);                          // off
    s.runFrames (blockFrames);
    CHECK (s.deck (1).loopBeats == 0);

    double before = s.beat (1);
    s.tap (1, Button::reloop);                          // before: waits
    s.runFrames (blockFrames);
    CHECK (s.beat (1) == Approx (before + 2 * blockFrames / rate).margin (exactly));
    s.toBeat (1, 17.5);
    s.tap (1, Button::reloop);
    s.runFrames (blockFrames);
    before = s.beat (1);
    s.tap (1, Button::reloop);                          // inside: on
    s.runFrames (blockFrames);
    CHECK (s.beat (1) == Approx (before + 2 * blockFrames / rate).margin (exactly));
    CHECK (s.deck (1).loopBeats == 4);
    s.tap (1, Button::reloop);

    s.toBeat (1, 25.06);                                // after: jumps to the start, as late as it was pressed
    before = s.beat (1);
    s.tap (1, Button::reloop);
    s.runFrames (blockFrames);
    CHECK (s.beat (1) == Approx (16 + before - 25 + 2 * blockFrames / rate).margin (exactly));
    CHECK (s.deck (1).loopBeats == 4);
    s.run (5);
    CHECK (s.isInTime());
}

TEST_CASE ("Jumps and moves take the loop along", "[booth][loop]")
{
    LoopStage s;
    auto& b = s.booth;
    b.setLoop (1, 16, 4);
    s.toBeat (1, 17.3);
    double before = s.beat (1);
    s.tap (1, Button::jumpForward, 8);
    s.runFrames (blockFrames);
    CHECK (s.deck (1).loopStart == Approx (24));
    CHECK (s.deck (1).loopBeats == Approx (4));
    CHECK (s.beat (1) == Approx (before + 8 + 2 * blockFrames / rate).margin (exactly));

    before = s.beat (1);
    s.tap (1, Button::moveLoopForward, 2);              // the playhead goes by whole loops, and only if it has to
    s.runFrames (blockFrames);
    CHECK (s.deck (1).loopStart == Approx (26));
    CHECK (s.beat (1) >= 26);
    CHECK (std::abs (std::remainder (s.beat (1) - before - 2 * blockFrames / rate, 4)) < exactly);
    CHECK_FALSE (b.press (1, Button::moveLoopBack, 27));
    CHECK_FALSE (b.press (1, Button::moveLoopForward, 230));
    CHECK (s.deck (1).loopStart == Approx (26));

    s.tap (1, Button::reloop);
    CHECK_FALSE (b.press (1, Button::jumpForward, 230));    // a jump never ends a track
    CHECK_FALSE (b.press (1, Button::jumpBack, 100));
    s.tap (1, Button::jumpBack, 32);
    s.runFrames (blockFrames);
    CHECK (s.beat (1) < 0);
    s.toBeat (1, 1);
    s.start = s.now();
    s.run (6);
    CHECK (s.isInTime());

    // Outside of the loop a click ends it, inside it stays.
    b.setLoop (1, 40, 8);
    b.seek (1, 21.6);
    s.runFrames (blockFrames);
    CHECK (s.deck (1).loopBeats == 8);
    b.seek (1, 24);                                     // exactly the end is outside
    s.runFrames (blockFrames);
    CHECK (s.deck (1).loopBeats == 0);
    CHECK (b.status (1).loopInSeconds == Approx (20));
}

TEST_CASE ("After a roll the track is where it would have been", "[booth][roll]")
{
    for (const bool hasSlip : { false, true })
    {
        CAPTURE (hasSlip);
        LoopStage s;
        auto& b = s.booth;
        if (hasSlip) s.tap (1, Button::slip);
        b.setLoop (1, 100, 4);
        s.tap (1, Button::reloop);
        s.toBeat (1, 8.02);
        const double before = s.beat (1);
        const Frame at = s.now();

        b.press (1, Button::roll, -1);
        s.run (0.6);
        CHECK (s.deck (1).loopStart == Approx (8));
        CHECK (s.deck (1).loopBeats == Approx (0.5));
        CHECK (s.beat (1) < 8.5 + exactly);
        b.press (1, Button::roll, -2);
        s.run (0.4);
        CHECK (s.deck (1).loopBeats == Approx (0.25));
        b.release (1, Button::roll, -2);
        s.runFrames (blockFrames);
        const double wouldBe = before + 2 * (double) (s.now() - at) / rate;
        CHECK (s.beat (1) == Approx (8 + std::fmod (wouldBe - 8, 0.5)).margin (0.0001));
        s.run (0.2);
        CHECK (s.deck (1).loopBeats == Approx (0.5));
        CHECK (s.deck (1).loopStart == Approx (8));
        b.release (1, Button::roll, -1);
        s.runFrames (blockFrames);

        CHECK (std::abs (s.beat (1) - before - 2 * (double) (s.now() - at) / rate) * rate / 2 < 1);
        CHECK (s.deck (1).loopBeats == 0);
        CHECK (s.deck (1).slip == hasSlip);
        CHECK (b.status (1).loopInSeconds == Approx (50));          // the loop from before
        s.start = s.now();
        s.run (3);
        CHECK (s.isInTime());
    }
}

TEST_CASE ("LOOP keeps a roll, and a roll in a loop leads back into it", "[booth][roll]")
{
    LoopStage s;
    auto& b = s.booth;
    s.toBeat (1, 8.02);
    b.press (1, Button::roll, oneBeat);
    s.run (1.3);
    const double before = s.beat (1);
    s.tap (1, Button::loop);
    b.release (1, Button::roll, oneBeat);
    s.runFrames (blockFrames);
    CHECK (s.deck (1).loopBeats == 1);
    CHECK_FALSE (s.deck (1).slip);
    CHECK (std::abs (std::remainder (s.beat (1) - before - 2 * blockFrames / rate, 1)) < exactly);
    s.run (3);
    CHECK (s.beat (1) < 9 + exactly);

    b.setLoop (1, 12, 8);
    s.run (1);
    b.press (1, Button::roll, -1);
    s.run (1.1);
    b.release (1, Button::roll, -1);
    s.start = s.now();
    s.run (6);
    CHECK (s.deck (1).loopStart == 12);
    CHECK (s.deck (1).loopBeats == 8);
    CHECK (s.isInTime());
}

TEST_CASE ("Saved loops", "[booth][loop]")
{
    LoopStage s;
    auto& b = s.booth;
    b.setLoop (1, 16, 4);
    s.toBeat (1, 16.5);
    s.tap (1, Button::hotCue, 3);
    REQUIRE (s.edits.size() == 1);
    CHECK (s.edits[0].cues.back().seconds == Approx (8).margin (exactly));
    CHECK (s.edits[0].cues.back().loopSeconds == Approx (2).margin (exactly));

    s.tap (1, Button::hotCue, 3);                       // its loop is on: off, and on it goes
    s.toBeat (1, 21.04);
    CHECK (s.deck (1).loopBeats == 0);
    double before = s.beat (1);
    s.tap (1, Button::hotCue, 3);                       // after it: back in time
    s.runFrames (blockFrames);
    CHECK (s.beat (1) == Approx (before - 5 + 2 * blockFrames / rate).margin (exactly));
    CHECK (s.deck (1).loopBeats == Approx (4).margin (exactly));
    s.run (3);
    CHECK (s.isInTime());

    // Paused: hear the loop as long as the pad is held.
    s.tap (1, Button::play);
    b.seek (1, 1);
    s.run (0.1);
    b.press (1, Button::hotCue, 3);
    s.run (4.6);
    CHECK (s.beat (1) >= 16);
    CHECK (s.beat (1) < 20);
    CHECK (s.deck (1).isPlaying);
    b.release (1, Button::hotCue, 3);
    s.run (0.1);
    CHECK_FALSE (s.deck (1).isPlaying);
    CHECK (s.deck (1).loopBeats == 0);
    CHECK (s.seconds (1) == Approx (8).margin (exactly));

    // Loaded again it is there, and off.
    const auto edited = s.edits.back();
    s.tracks[2] = std::make_shared<Track> (edited);
    b.load (1, s.tracks[2]);
    s.run (0.1);
    CHECK (s.deck (1).loopBeats == 0);
    b.seek (1, 7);
    s.tap (1, Button::play);
    s.run (4);
    CHECK (s.seconds (1) > 10.9);
}

TEST_CASE ("The last track that plays repeats its end instead of stopping", "[booth][loop]")
{
    BoothStage s;
    TrackSpec t;
    t.seconds = 24;
    // Twenty seconds of sound, and a tail of nothing.
    t.sound = engine::test::soundOf ((Frame) (24 * rate), [] (Frame i) { return i < 20 * rate ? 0.5 * std::sin (i * 0.03) : 0.0; });
    s.load (0, t);
    s.booth.seek (0, 15);
    s.tap (0, Button::play);
    s.run (30);
    CHECK (s.booth.status (0).repeatsItsEnd);
    CHECK_FALSE (s.booth.status (0).notice.empty());
    for (double at = 1; at + 2 < 30; ++at)
        CHECK (engine::test::levelOf (s.sound (0), (std::size_t) (at * rate), (std::size_t) ((at + 2) * rate)) > -40);

    // With another deck that is heard, the track ends as usual.
    BoothStage two;
    t.id = 2;
    two.load (0, t);
    two.load (1, TrackSpec {});
    two.tap (1, Button::play);
    two.booth.seek (0, 18);
    two.tap (0, Button::play);
    two.run (8);
    CHECK_FALSE (two.deck (0).isPlaying);
}
