#include "BoothStage.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz;
using namespace spritz::booth;
using namespace spritz::booth::test;
using Catch::Approx;

namespace
{
using Lamp = DeckStatus::Lamp;
constexpr double exactly = 1.0e-6, aBlock = 1.01 * 512 / 44100;

Cue cueAt (int slot, double seconds, double loop = 0)
{
    Cue c;
    c.slot = slot;
    c.seconds = seconds;
    c.loopSeconds = loop;
    return c;
}

/** Something to hear at every moment. */
TrackSpec tone()
{
    TrackSpec s;
    s.sound = engine::test::sineAt (200, 0.5, (Frame) (60 * rate));
    s.seconds = 60;
    s.cues = { cueAt (Cue::mainCue, 10), cueAt (0, 20), cueAt (1, 30) };
    return s;
}

/** The states in which CUE can be pressed. */
enum class From { playing, atCue, elsewhere, heldStill, previewingHotCue, atEnd };

void bring (BoothStage& s, From from)
{
    auto& b = s.booth;
    b.press (0, Button::quantize);
    b.release (0, Button::quantize);

    switch (from)
    {
        case From::playing:             s.tap (0, Button::play); break;
        case From::atCue:               break;
        case From::elsewhere:           b.seek (0, 12.3); break;
        case From::heldStill:           s.tap (0, Button::play); s.run (0.5); b.scratch (0, 0); break;
        case From::previewingHotCue:    b.press (0, Button::hotCue, 0); break;
        case From::atEnd:               b.seek (0, 59.5); s.tap (0, Button::play); s.booth.setSettings ([] { Settings x; x.repeatsTheEnd = false; return x; }()); s.run (1.5); break;
    }
    s.run (0.5);
}
}

TEST_CASE ("CUE does what the table says", "[booth][cue]")
{
    struct Row
    {
        From from;
        bool soundsWhileHeld;
        double cueAfter;                                // -1: where the deck was
        bool playsAfterCuePlay;                         // in the other mode, after the release
    };

    for (const auto& row : { Row { From::playing, false, 10, true }, Row { From::atCue, true, 10, true }, Row { From::elsewhere, false, 12.3, true },
                             Row { From::heldStill, false, -1, true }, Row { From::atEnd, false, 10, false } })
    {
        CAPTURE ((int) row.from);
        BoothStage s;
        s.load (0, tone());
        REQUIRE (s.seconds (0) == Approx (10).margin (exactly));
        bring (s, row.from);
        const double before = s.seconds (0), cue = row.cueAfter < 0 ? before : row.cueAfter;

        s.booth.press (0, Button::cue);
        const Frame pressed = s.now();
        s.runFrames (engine::quantum);
        s.run (0.4);
        const float heard = s.peakSince (0, pressed + 512);
        CHECK ((heard > 0.1f) == row.soundsWhileHeld);
        CHECK (s.booth.status (0).cueSeconds == Approx (cue).margin (exactly));
        if (row.soundsWhileHeld)
        {
            CHECK (s.booth.status (0).isPreviewing);
            CHECK (s.booth.status (0).playLamp == Lamp::off);
            CHECK (s.booth.status (0).cueLamp == Lamp::on);
            CHECK (s.seconds (0) == Approx (cue + 0.4).margin (2 * aBlock));
        }

        s.booth.release (0, Button::cue);
        if (row.from == From::heldStill) s.booth.endScratch (0);
        const Frame released = s.now();
        s.run (0.2);
        if (row.from == From::heldStill) continue;      // it was playing, and does so again
        CHECK (s.seconds (0) == Approx (cue).margin (exactly));
        CHECK (s.peakSince (0, released + (Frame) (0.03 * rate)) < 1.0e-4f);
        CHECK (s.booth.status (0).cueLamp == Lamp::on);

        // The next press hears it.
        s.booth.press (0, Button::cue);
        s.run (0.2);
        CHECK (s.deck (0).isPlaying);
    }
}

TEST_CASE ("In the other mode letting go of CUE plays", "[booth][cue]")
{
    for (const auto from : { From::playing, From::atCue, From::elsewhere })
    {
        CAPTURE ((int) from);
        BoothStage s;
        s.booth.setSettings ([] { Settings x; x.cueMode = Settings::CueMode::cuePlay; return x; }());
        s.load (0, tone());
        bring (s, from);

        s.booth.press (0, Button::cue);
        s.run (0.3);
        CHECK_FALSE (s.deck (0).isPlaying);
        const double cue = s.booth.status (0).cueSeconds;
        CHECK (cue == Approx (from == From::elsewhere ? 12.3 : 10.0).margin (exactly));
        CHECK (s.seconds (0) == Approx (cue).margin (exactly));

        s.booth.release (0, Button::cue);
        s.run (0.3);
        CHECK (s.deck (0).isPlaying);
        CHECK (s.seconds (0) == Approx (cue + 0.3).margin (aBlock));

        // Losing the keyboard isn't letting go in order to play.
        s.booth.press (0, Button::cue);
        s.booth.releaseAll();
        s.run (0.2);
        CHECK_FALSE (s.deck (0).isPlaying);
    }
}

TEST_CASE ("PLAY while CUE is held plays on without a trace", "[booth][cue]")
{
    BoothStage cued, played;
    for (auto* s : { &cued, &played }) s->load (0, tone());

    cued.booth.press (0, Button::cue);
    played.tap (0, Button::play);
    for (auto* s : { &cued, &played }) s->run (0.2);
    cued.tap (0, Button::play);
    CHECK (cued.booth.status (0).playLamp == Lamp::on);
    for (auto* s : { &cued, &played }) s->run (0.2);
    cued.booth.release (0, Button::cue);
    for (auto* s : { &cued, &played }) s->run (0.6);

    CHECK (cued.sound (0) == played.sound (0));

    // The latch was for that press. The next one finds a deck that plays.
    cued.tap (0, Button::cue);
    cued.run (0.1);
    CHECK_FALSE (cued.deck (0).isPlaying);
    CHECK (cued.seconds (0) == Approx (10).margin (exactly));
}

TEST_CASE ("Holders are counted, and the last one ends the preview", "[booth][cue]")
{
    BoothStage s;
    s.load (0, tone());

    SECTION ("mouse and controller on the same button")
    {
        s.booth.press (0, Button::cue);
        s.run (0.2);
        s.booth.press (0, Button::cue);
        s.booth.release (0, Button::cue);
        s.run (0.2);
        CHECK (s.deck (0).isPlaying);
        CHECK (s.seconds (0) == Approx (10.4).margin (2 * aBlock));
        s.booth.release (0, Button::cue);
        s.run (0.1);
        CHECK (s.seconds (0) == Approx (10).margin (exactly));
    }
    SECTION ("pad B while pad A is held")
    {
        s.booth.press (0, Button::hotCue, 0);
        s.run (0.2);
        s.booth.press (0, Button::hotCue, 1);
        s.run (0.2);
        CHECK (s.seconds (0) == Approx (30.2).margin (2 * aBlock));
        s.booth.release (0, Button::hotCue, 0);
        s.run (0.2);
        CHECK (s.deck (0).isPlaying);
        s.booth.release (0, Button::hotCue, 1);
        s.run (0.1);
        CHECK_FALSE (s.deck (0).isPlaying);
        CHECK (s.seconds (0) == Approx (30).margin (exactly));
    }
    SECTION ("CUE while a pad is held")
    {
        s.booth.press (0, Button::hotCue, 0);
        s.run (0.2);
        s.booth.press (0, Button::cue);
        s.run (0.2);
        CHECK (s.seconds (0) == Approx (10.2).margin (2 * aBlock));
        s.booth.release (0, Button::cue);
        s.run (0.1);
        CHECK (s.deck (0).isPlaying);
        s.booth.release (0, Button::hotCue, 0);
        s.run (0.1);
        CHECK (s.seconds (0) == Approx (10).margin (exactly));
    }
    SECTION ("the window loses the keyboard")
    {
        s.booth.press (0, Button::cue);
        s.run (0.2);
        const Frame lost = s.now();
        s.booth.releaseAll();
        s.run (0.2);
        CHECK (s.peakSince (0, lost + (Frame) (0.05 * rate)) < 1.0e-4f);
        CHECK (s.seconds (0) == Approx (10).margin (exactly));
        // The key comes up later, and that is nothing any more.
        s.tap (0, Button::play);
        s.booth.release (0, Button::cue);
        s.run (0.1);
        CHECK (s.deck (0).isPlaying);
    }
}

TEST_CASE ("The place to return to is that of the press", "[booth][cue]")
{
    BoothStage s;
    auto track = s.load (0, tone());
    s.booth.press (0, Button::hotCue, 0);
    s.run (0.2);

    auto moved = std::make_shared<Track> (*track);
    for (auto& c : moved->cues) if (c.slot == 0) c.seconds += 1;
    s.booth.updateTrack (moved);
    s.run (0.1);
    s.booth.release (0, Button::hotCue, 0);
    s.run (0.1);
    CHECK (s.seconds (0) == Approx (20).margin (exactly));
    s.booth.press (0, Button::hotCue, 0);
    s.booth.release (0, Button::hotCue, 0);
    s.run (0.1);
    CHECK (s.seconds (0) == Approx (21).margin (exactly));
}

TEST_CASE ("Pads store, clear and take back", "[booth][cue]")
{
    BoothStage s;
    s.load (0, tone());
    s.booth.seek (0, 15.1);
    s.run (0.1);

    s.tap (0, Button::hotCue, 4);
    REQUIRE (s.edits.size() == 1);
    CHECK (s.edits[0].cues.back().slot == 4);
    CHECK (s.edits[0].cues.back().seconds == Approx (15).margin (exactly));      // on the beat
    CHECK (s.seconds (0) == Approx (15.1).margin (exactly));
    CHECK_FALSE (s.deck (0).isPlaying);

    s.tap (0, Button::clearHotCue, 4);
    CHECK (s.booth.status (0).track->cues.size() == 3);
    s.booth.undoCueEdit (0);
    CHECK (s.booth.status (0).track->cues.size() == 4);
    s.booth.undoCueEdit (0);
    CHECK (s.booth.status (0).track->cues.size() == 3);

    // Cleared while it is held: the deck stands again, and the release is nothing.
    s.booth.press (0, Button::hotCue, 1);
    s.run (0.2);
    s.tap (0, Button::clearHotCue, 1);
    s.run (0.1);
    CHECK_FALSE (s.deck (0).isPlaying);
    CHECK (s.seconds (0) == Approx (30).margin (exactly));
    s.tap (0, Button::play);
    s.booth.release (0, Button::hotCue, 1);
    s.run (0.1);
    CHECK (s.deck (0).isPlaying);
}

TEST_CASE ("PLAY does what the table says", "[booth][play]")
{
    BoothStage s;
    CHECK_FALSE (s.booth.press (0, Button::play));      // empty
    CHECK_FALSE (s.booth.press (0, Button::cue));
    CHECK (s.booth.status (0).playLamp == Lamp::off);
    CHECK (s.booth.status (0).cueLamp == Lamp::off);

    s.load (0, tone());
    CHECK (s.booth.status (0).playLamp == Lamp::slow);
    s.tap (0, Button::play);
    CHECK (s.booth.status (0).playLamp == Lamp::on);
    CHECK (s.booth.status (0).cueLamp == Lamp::off);
    s.run (1);
    s.tap (0, Button::play);
    s.run (0.1);
    CHECK (s.seconds (0) == Approx (11).margin (aBlock));
    CHECK (s.booth.status (0).playLamp == Lamp::slow);
    CHECK (s.booth.status (0).cueLamp == Lamp::fast);

    s.booth.setSettings ([] { Settings x; x.repeatsTheEnd = false; return x; }());
    s.booth.seek (0, 59.5);
    s.tap (0, Button::play);
    s.run (1);
    CHECK_FALSE (s.deck (0).isPlaying);
    CHECK (s.booth.status (0).playLamp == Lamp::off);
    CHECK_FALSE (s.booth.press (0, Button::play));

    // What played before doesn't start the next track.
    auto other = tone();
    other.id = 2;
    s.load (0, other);
    s.run (0.1);
    CHECK_FALSE (s.deck (0).isPlaying);
}

TEST_CASE ("Two presses between two blocks don't confuse each other", "[booth][play]")
{
    BoothStage s;
    s.load (0, tone());
    s.tap (0, Button::play);
    s.tap (0, Button::play);
    s.run (0.1);
    CHECK_FALSE (s.deck (0).isPlaying);
    s.booth.press (0, Button::cue);
    s.booth.press (0, Button::play);
    s.booth.release (0, Button::cue);
    s.run (0.2);
    CHECK (s.deck (0).isPlaying);
    s.booth.seek (0, 40);
    s.tap (0, Button::cue);
    s.run (0.1);
    CHECK (s.seconds (0) == Approx (10).margin (exactly));
}
