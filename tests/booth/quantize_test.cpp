#include "BoothStage.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

using namespace spritz;
using namespace spritz::booth;
using namespace spritz::booth::test;
using Catch::Approx;

namespace
{
constexpr double exactly = 1.0e-6, halfMillisecond = 0.0005 * rate;

TrackSpec clicks (TrackId id, std::vector<Cue> cues = {})
{
    TrackSpec s;
    s.id = id;
    s.cues = std::move (cues);
    return s;
}

Cue padAt (int slot, double seconds)
{
    Cue c;
    c.slot = slot;
    c.seconds = seconds;
    return c;
}

/** Decks 0 and 1 on the beat, with key lock off so that clicks stay clicks. */
void playBoth (BoothStage& s, const TrackSpec& a, const TrackSpec& b)
{
    for (int d = 0; d < 2; ++d)
    {
        s.load (d, d == 0 ? a : b);
        s.tap (d, Button::keyLock);
        s.booth.seek (d, 0);
        s.tap (d, Button::play);
        s.run (1);
    }
}

/** To a time after a beat of a deck, as it is heard. Blocks are 11.6 ms, so within half of one. */
void runToOffset (BoothStage& s, int deck, double offsetSeconds, double latency)
{
    const auto distance = [&] { return std::remainder (s.seconds (deck) - latency - offsetSeconds, 0.5); };
    for (int guard = 0; guard < 200 && std::abs (distance()) > 0.006; ++guard) s.runFrames (blockFrames);
}
}

TEST_CASE ("Cues are set to the closest beat of what is heard", "[booth][quantize]")
{
    struct Row { double at, snap; bool quantize, hasGrid; double stored; };

    for (const auto& row : { Row { 2.749, 1, true, true, 2.5 }, Row { 2.751, 1, true, true, 3.0 }, Row { 2.75, 1, true, true, 3.0 },
                             Row { 2.62, 0.25, true, true, 2.625 }, Row { 3.4, 4, true, true, 4.0 },
                             Row { 2.62, 1, false, true, 2.62 }, Row { 2.62, 1, true, false, 2.62 }, Row { 0.1, 1, true, true, 0.0 } })
    {
        CAPTURE (row.at, row.snap, row.quantize, row.hasGrid);
        BoothStage s;
        s.booth.setSettings ([&] { Settings x; x.snapBeats = row.snap; return x; }());
        auto track = clicks (1);
        track.hasGrid = row.hasGrid;
        s.load (0, track);
        if (! row.quantize) s.tap (0, Button::quantize);
        CHECK (s.booth.status (0).canQuantize == row.hasGrid);

        s.booth.seek (0, row.at);
        s.tap (0, Button::hotCue, 2);
        REQUIRE (s.edits.size() == 1);
        CHECK (s.edits.back().cues.back().seconds == Approx (row.stored).margin (exactly));

        s.tap (0, Button::cue);
        CHECK (s.booth.status (0).cueSeconds == Approx (row.stored).margin (exactly));
        s.run (0.05);
        CHECK (s.seconds (0) == Approx (row.stored).margin (exactly));
    }
}

TEST_CASE ("A cue is set where the click was heard, whatever the latency", "[booth][quantize]")
{
    for (const double latency : { 0.0, 0.012, 0.05, 0.2 })
    {
        CAPTURE (latency);
        BoothStage s (latency);
        s.load (0, clicks (1));
        s.tap (0, Button::quantize);
        s.tap (0, Button::play);
        s.run (3);
        s.tap (0, Button::hotCue, 0);
        const double rendered = s.seconds (0);
        CHECK (std::abs (s.edits.back().cues.back().seconds - (rendered - latency)) * rate < 64);
    }
}

TEST_CASE ("A cue that is pressed early or late lands in time", "[booth][quantize][phase]")
{
    for (const double latency : { 0.0, 0.04 })
    {
        for (const double offset : { 0.030, 0.200, 0.230, -0.030, -0.200 })
        {
            CAPTURE (latency, offset);
            BoothStage s (latency);
            playBoth (s, clicks (1), clicks (2, { padAt (0, 20) }));
            runToOffset (s, 1, offset, latency);

            const double heard = s.seconds (1) - latency, meant = std::remainder (heard, 0.5);
            const Frame pressed = s.now();
            s.tap (1, Button::hotCue, 0);
            s.runFrames (blockFrames);

            // As far from the cue as the hand was from the beat, and the delay until it sounds on top.
            CHECK (s.seconds (1) == Approx (20 + meant + latency + (double) blockFrames / rate).margin (exactly));
            s.run (4);
            CHECK (worstDistance (s, 0, 1, pressed + (Frame) (0.5 * rate)) < halfMillisecond);
            CHECK (s.booth.status (1).sync == DeckStatus::Sync::beat);
        }
    }
}

TEST_CASE ("What is hidden before a track is silence, not a jump by a beat", "[booth][quantize][phase]")
{
    BoothStage s;
    playBoth (s, clicks (1), clicks (2, { padAt (0, 0) }));
    s.run (2);
    runToOffset (s, 1, -0.1, 0);
    const Frame pressed = s.now();
    s.tap (1, Button::hotCue, 0);
    s.runFrames (blockFrames);
    CHECK (s.seconds (1) < 0);
    s.run (3);
    CHECK (worstDistance (s, 0, 1, pressed + 4096) < halfMillisecond);
}

TEST_CASE ("A click on the waveform keeps time, and a deliberate offset too", "[booth][quantize][phase]")
{
    BoothStage s;
    playBoth (s, clicks (1), clicks (2));
    s.booth.nudge (1, 0.04);                            // 20 ms
    s.run (2);
    REQUIRE (s.deck (1).phaseOffset == Approx (0.04).margin (exactly));

    s.booth.seek (1, 40.17);
    const Frame moved = s.now();
    s.run (4);
    const double apart = worstDistance (s, 0, 1, moved + 4096);
    CHECK (apart == Approx (0.02 * rate).margin (1.5));

    // Without quantize the click is taken at its word, and the lamp doesn't claim that the beats fit.
    s.tap (1, Button::quantize);
    s.booth.seek (1, 50.17);
    s.runFrames (blockFrames);
    CHECK (s.seconds (1) == Approx (50.17 + (double) blockFrames / rate).margin (exactly));
    s.run (0.5);
    CHECK (s.booth.status (1).sync == DeckStatus::Sync::tempo);
}

TEST_CASE ("PLAY from a pause starts in time with what is heard", "[booth][quantize][phase]")
{
    for (const double latency : { 0.0, 0.04 })
    {
        for (const double offset : { 0.030, 0.230, -0.060 })
        {
            CAPTURE (latency, offset);
            BoothStage s (latency);
            s.load (0, clicks (1));
            s.load (1, clicks (2));
            for (int d = 0; d < 2; ++d) s.tap (d, Button::keyLock);
            s.tap (0, Button::play);
            s.booth.seek (1, 10);
            s.run (2);
            runToOffset (s, 0, offset, latency);

            const double meant = std::remainder (s.seconds (0) - latency, 0.5);
            const Frame pressed = s.now();
            s.tap (1, Button::play);
            s.runFrames (blockFrames);
            CHECK (s.seconds (1) == Approx (10 + meant + latency + (double) blockFrames / rate).margin (exactly));
            s.run (3);
            CHECK (worstDistance (s, 0, 1, pressed + 4096) < halfMillisecond);
        }
    }

    // On its own, or without quantize, exactly from where it is.
    BoothStage alone;
    alone.load (0, clicks (1));
    alone.booth.seek (0, 10.123);
    alone.tap (0, Button::play);
    alone.runFrames (blockFrames);
    CHECK (alone.seconds (0) == Approx (10.123 + (double) blockFrames / rate).margin (exactly));

    alone.load (1, clicks (2));
    alone.tap (1, Button::quantize);
    alone.booth.seek (1, 5.05);
    alone.tap (1, Button::play);
    alone.runFrames (blockFrames);
    CHECK (alone.seconds (1) == Approx (5.05 + (double) blockFrames / rate).margin (exactly));
    CHECK (alone.booth.status (1).sync == DeckStatus::Sync::tempo);
}
