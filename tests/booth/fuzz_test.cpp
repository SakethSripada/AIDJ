#include "BoothStage.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <random>

using namespace spritz;
using namespace spritz::booth;
using namespace spritz::booth::test;
using Lamp = DeckStatus::Lamp;
using Sync = DeckStatus::Sync;

namespace
{
/** Presses anything on two decks, and writes down what it did. */
struct Clumsy
{
    Clumsy (BoothStage& s, unsigned seed) : stage (s), random (seed) {}

    int below (int n)                                   { return (int) (random() % (unsigned) n); }

    void act()
    {
        auto& b = stage.booth;
        const int deck = below (2);

        switch (below (12))
        {
            case 0:     note ("seek", deck); b.seek (deck, below (119)); break;
            case 1:     note ("nudge", deck); b.nudge (deck, 0.01 * (below (9) - 4)); break;
            case 2:     note ("scratch", deck); b.scratch (deck, (float) (below (9) - 4) * 0.5f); break;
            case 3:     note ("endScratch", deck); b.endScratch (deck); break;
            case 4:     note ("tempo", deck); b.setTempo (deck, 0.95 + 0.01 * below (11)); break;
            case 5:
            case 6:
            case 7:
                if (! held.empty())
                {
                    const auto which = (std::size_t) below ((int) held.size());
                    const auto h = held[which];
                    held.erase (held.begin() + (std::ptrdiff_t) which);
                    note ("let go of " + std::string (nameOf (h.button)) + " " + std::to_string (h.argument), h.deck);
                    b.release (h.deck, h.button, h.argument);
                    break;
                }
                [[fallthrough]];
            default:
            {
                const auto button = (Button) below ((int) Button::spinback + 1);
                const int argument = below (4);
                note (std::string (nameOf (button)) + " " + std::to_string (argument), deck);
                b.press (deck, button, argument);
                held.push_back ({ deck, argument, button });
            }
        }
    }

    void letGo()
    {
        note ("releaseAll", 0);
        stage.booth.releaseAll();
        held.clear();
    }

    void note (const std::string& what, int deck)       { log += what + (deck == 0 ? " A, " : " B, "); }

    struct Held { int deck, argument; Button button; };
    BoothStage& stage;
    std::mt19937 random;
    std::vector<Held> held;
    std::string log;
};
}

TEST_CASE ("Whatever is pressed, the decks end up in order", "[booth][fuzz]")
{
    for (unsigned seed = 1; seed <= 25; ++seed)
    {
        BoothStage s;
        for (int d = 0; d < 2; ++d)
        {
            TrackSpec t;
            t.id = d + 1;
            t.bpm = d == 0 ? 120 : 126;
            t.hasGrid = seed % 5 != 0 || d == 0;
            for (int slot = 0; slot < 2; ++slot)
            {
                Cue c;
                c.slot = slot;
                c.seconds = 20 + 30 * slot;
                c.loopSeconds = slot == 1 ? 120 / t.bpm : 0;
                t.cues.push_back (c);
            }
            s.load (d, t);
        }

        Clumsy hands (s, seed);
        for (int round = 0; round < 10; ++round)
        {
            // Most of what can go wrong needs decks that play.
            for (int d = 0; d < 2; ++d)
            {
                if (s.deck (d).isPlaying || hands.below (5) == 0) continue;
                s.booth.seek (d, 10 + hands.below (60));
                s.tap (d, Button::play);
                hands.note ("seek and play", d);
            }

            for (int i = 0; i < 6; ++i)
            {
                hands.act();
                if (hands.below (3) != 0) s.runFrames (blockFrames * (1 + hands.below (12)));
            }

            hands.letGo();
            s.run (0.3);
            CAPTURE (seed, hands.log);

            for (int d = 0; d < 2; ++d)
            {
                CAPTURE (d);
                const auto status = s.booth.status (d);
                const auto deck = s.deck (d);
                CHECK_FALSE (status.isPreviewing);
                CHECK_FALSE ((deck.isScratching && deck.rate >= 0));                // reverse as a switch goes on
                CHECK ((status.playLamp == Lamp::on) == (deck.isPlaying || deck.isScratching));
                if (! deck.isPlaying && ! deck.isScratching && deck.rate == 0 && deck.sourceSeconds < 119.9)
                    CHECK (status.playLamp == Lamp::slow);
                CHECK ((status.sync != Sync::off) == deck.followsTempo);
                CHECK ((status.sync == Sync::beat) == deck.locksPhase);

                // Nobody holds a loop any more, so if there is one, it's the one that RELOOP goes to.
                if (deck.loopBeats > 0) CHECK (std::abs (status.loopInSeconds * status.track->analysis->grid.bpmAt (0) / 60 - deck.loopStart) < 1.0e-4);

                // A loop that isn't of whole beats has none in common with the set as long as it is on.
                if (deck.isPlaying && deck.locksPhase && std::abs (std::remainder (deck.loopBeats, 1.0)) < 1.0e-9)
                {
                    const double off = std::remainder (deck.beat - deck.phaseOffset - s.engine.snapshot().beat, 1.0);
                    CHECK (std::abs (off) < 1.0e-6);
                }
            }
        }

        // And everything can be played again.
        for (int d = 0; d < 2; ++d)
        {
            if (s.booth.status (d).isPreviewing || s.booth.status (d).playLamp == Lamp::on) continue;
            s.run (4);                                  // a brake may still be on
            s.booth.seek (d, 5);
            s.tap (d, Button::play);
            s.run (0.1);
            CAPTURE (seed, d, hands.log);
            CHECK (s.deck (d).isPlaying);
        }
    }
}
