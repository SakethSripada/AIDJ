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

/** Two decks in time. The first one is left alone. */
struct SlipStage : BoothStage
{
    SlipStage()
    {
        for (int d = 0; d < 2; ++d)
        {
            TrackSpec t;
            t.id = d + 1;
            for (int slot = 0; slot < 2; ++slot)
            {
                Cue c;
                c.slot = slot;
                c.seconds = 40 + 10 * slot;
                t.cues.push_back (c);
            }
            load (d, t);
            tap (d, Button::keyLock);
            booth.seek (d, 0);
        }
        tap (0, Button::play);
        tap (1, Button::play);
        run (4);
    }

    /** The second deck is where it would have been. */
    double lost() const                                 { return (seconds (1) - seconds (0)) * rate; }
};
}

TEST_CASE ("In slip mode the track goes on underneath", "[booth][slip]")
{
    enum class Way { pause, scratch, loop, hotCue, reverse, roll };

    for (const auto way : { Way::pause, Way::scratch, Way::loop, Way::hotCue, Way::reverse, Way::roll })
    {
        CAPTURE ((int) way);
        SlipStage s;
        auto& b = s.booth;
        REQUIRE (std::abs (s.lost()) < 0.01);
        s.tap (1, Button::slip);
        s.run (0.3);

        switch (way)
        {
            case Way::pause:
                s.tap (1, Button::play);
                s.run (1.2);
                CHECK_FALSE (s.deck (1).isPlaying);
                s.tap (1, Button::play);
                break;
            case Way::scratch:
                b.scratch (1, -3);
                s.run (0.7);
                b.scratch (1, 2);
                s.run (0.2);
                b.endScratch (1);
                break;
            case Way::loop:
                s.tap (1, Button::loop, 1);
                s.run (2.2);
                s.tap (1, Button::loop, 1);
                break;
            case Way::hotCue:
                b.press (1, Button::hotCue, 0);
                s.run (1.3);
                CHECK (s.seconds (1) > 40);
                b.release (1, Button::hotCue, 0);
                break;
            case Way::reverse:
                b.press (1, Button::reverse);
                s.run (1);
                CHECK (s.deck (1).rate < 0);
                b.release (1, Button::reverse);
                break;
            case Way::roll:
                b.press (1, Button::roll, -1);
                s.run (1);
                b.release (1, Button::roll, -1);
                break;
        }

        s.run (0.2);
        CHECK (std::abs (s.lost()) < 1);
        CHECK (s.deck (1).isPlaying);
        CHECK (s.deck (1).slip);

        // Switched off in the middle of something, it goes back at once.
        s.tap (1, Button::loop, 0);
        s.run (3);
        s.tap (1, Button::slip);
        s.runFrames (blockFrames);
        CHECK (std::abs (s.lost()) < 1);
        CHECK (s.deck (1).loopBeats == 0);
        CHECK_FALSE (s.deck (1).slip);
    }
}

TEST_CASE ("The track underneath follows changes of tempo", "[booth][slip]")
{
    SlipStage s;
    s.booth.setTempo (0, 1.05);                         // 126
    s.run (0.3);
    s.tap (1, Button::slip);
    s.booth.press (1, Button::roll, 3);
    s.run (2);
    s.booth.setTempo (0, 128.0 / 120);
    s.run (1.8);
    s.booth.release (1, Button::roll, 3);
    const Frame from = s.now();
    s.run (4);
    CHECK (worstDistance (s, 0, 1, from + 4096) < halfMillisecond);
}

TEST_CASE ("Reverse and censor", "[booth][slip]")
{
    SlipStage s;
    auto& b = s.booth;

    // Held, it always covers something.
    b.press (1, Button::reverse);
    s.run (1);
    CHECK (s.booth.status (1).playLamp == DeckStatus::Lamp::on);
    b.release (1, Button::reverse);
    s.run (0.1);
    CHECK (std::abs (s.lost()) < 1);
    CHECK_FALSE (s.deck (1).slip);

    // As a switch, it really goes back, and then on in time.
    const double before = s.seconds (1);
    s.tap (1, Button::reverse, 1);
    s.run (1);
    s.tap (1, Button::reverse, 1);
    s.runFrames (blockFrames);
    CHECK (s.seconds (1) == Approx (before - 1).margin (0.3));
    const Frame from = s.now();
    s.run (3);
    CHECK (worstDistance (s, 0, 1, from + 4096) < halfMillisecond);

    // Backward to the start: it stands there.
    s.tap (1, Button::reverse, 1);
    s.run (12);
    CHECK (s.seconds (1) == Approx (0).margin (exactly));
    CHECK_FALSE (s.deck (1).isPlaying);
    CHECK (b.status (1).playLamp == DeckStatus::Lamp::slow);
}

TEST_CASE ("Brakes end in a pause, and PLAY picks the track up again", "[booth][brake]")
{
    SlipStage s;
    auto& b = s.booth;
    s.tap (1, Button::brake, 500);
    s.run (0.25);
    CHECK (s.deck (1).rate < 0.9);
    CHECK (s.deck (1).rate > 0.1);
    s.run (0.5);
    CHECK_FALSE (s.deck (1).isPlaying);
    CHECK (s.deck (1).rate == 0);
    CHECK (b.status (1).playLamp == DeckStatus::Lamp::slow);
    CHECK (b.status (1).cueLamp == DeckStatus::Lamp::fast);

    // CUE does what it does in a pause: here is the cue now.
    s.tap (1, Button::quantize);
    const double stopped = s.seconds (1);
    s.tap (1, Button::cue);
    CHECK (b.status (1).cueSeconds == Approx (stopped).margin (exactly));
    s.tap (1, Button::quantize);

    s.tap (1, Button::play);
    s.run (1);
    s.tap (1, Button::brake, 1000);
    s.run (0.4);
    const double slow = s.deck (1).rate;
    s.tap (1, Button::play);
    s.runFrames (blockFrames);
    CHECK (s.deck (1).isPlaying);
    CHECK (s.deck (1).rate >= slow);
    s.run (1);
    CHECK (s.deck (1).rate == Approx (1).margin (1.0e-6));

    const double before = s.seconds (1);
    s.tap (1, Button::spinback, 800);
    s.run (1.2);
    CHECK_FALSE (s.deck (1).isPlaying);
    CHECK (s.seconds (1) < before - 0.8);
    CHECK (s.seconds (1) > before - 3);

    // In the first deck nothing of this was heard.
    CHECK (s.deck (0).isPlaying);
}

TEST_CASE ("A hand on the platter: PLAY is about afterwards", "[booth][scratch]")
{
    SlipStage s;
    auto& b = s.booth;
    b.scratch (1, 0);
    s.run (0.3);
    s.tap (1, Button::play);
    b.endScratch (1);
    s.run (0.2);
    CHECK_FALSE (s.deck (1).isPlaying);

    b.scratch (1, 0.5f);
    s.run (0.2);
    s.tap (1, Button::play);
    b.endScratch (1);
    s.run (0.2);
    CHECK (s.deck (1).isPlaying);
    const Frame from = s.now();
    s.run (3);
    CHECK (worstDistance (s, 0, 1, from) < halfMillisecond);

    // The controller is gone with the hand still on it.
    b.scratch (1, 1.7f);
    s.run (0.2);
    b.releaseAll();
    s.run (0.2);
    CHECK_FALSE (s.deck (1).isScratching);
    CHECK (s.deck (1).isPlaying);
}
