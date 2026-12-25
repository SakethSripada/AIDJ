#include "BoothStage.h"
#include <atomic>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <thread>

using namespace spritz;
using namespace spritz::booth;
using namespace spritz::booth::test;
using Catch::Approx;
using engine::DeckParam;
using engine::deckParam;

namespace
{
constexpr double halfMillisecond = 0.0005 * rate;

TrackSpec track (TrackId id, double bpm = 120)
{
    TrackSpec s;
    s.id = id;
    s.bpm = bpm;
    return s;
}

/** Two tracks of a plan, both playing. */
struct PlannedStage : BoothStage
{
    PlannedStage()
    {
        std::vector<engine::test::PlannedTrack> planned;
        for (int d = 0; d < 2; ++d)
        {
            add (track (d + 1));
            engine::test::PlannedTrack p;
            p.deck = d;
            p.asset = assets[d + 1];
            p.id = (std::uint64_t) d + 1;
            p.endBeat = 200;
            planned.push_back (p);
        }
        auto plan = engine::test::planOf (planned);
        plan->validFrom = 0;
        engine.publish (plan);
        run (3);
        REQUIRE (deck (0).isPlaying);
        REQUIRE_FALSE (deck (0).isTaken);
    }
};
}

TEST_CASE ("A person always wins, and an agent can't move what a person holds", "[booth][hands]")
{
    BoothStage s;
    auto& b = s.booth;
    const auto low = deckParam (0, DeckParam::low);

    CHECK (b.set (low, 0.5f, Hand::agent));
    CHECK (b.set (low, 0.8f));
    CHECK_FALSE (b.set (low, 0.1f, Hand::agent));
    CHECK_FALSE (b.status (0).notice.empty());
    b.letGo (low, Hand::agent);
    s.run (0.1);
    CHECK (s.engine.snapshot().value (low) == 0.8f);
    CHECK (b.set (deckParam (0, DeckParam::high), 0.3f, Hand::agent));      // another knob is free
    b.letGo (low);
    CHECK (b.set (low, 0.1f, Hand::agent));

    s.load (0, track (1));
    s.tap (0, Button::play);
    CHECK_FALSE (b.press (0, Button::play, 0, Hand::agent));
    CHECK_FALSE (b.seek (0, 10, Hand::agent));
    CHECK (b.load (0, s.add (track (2)), true, Hand::agent) == Booth::LoadResult::deckIsPlaying);
    b.copyDeck (0, 0, Hand::agent);
    s.run (0.2);
    CHECK (s.deck (0).isPlaying);
    CHECK (b.status (0).takenBy == Hand::person);

    // Given back, agents may play it, and a person can take it from them.
    b.giveBack (0);
    CHECK (b.press (0, Button::play, 0, Hand::agent));
    b.release (0, Button::play, 0, Hand::agent);
    s.run (0.1);
    CHECK_FALSE (s.deck (0).isPlaying);
    CHECK (b.press (0, Button::play));
    CHECK (b.status (0).takenBy == Hand::person);
    CHECK_FALSE (b.press (0, Button::cue, 0, Hand::agent));

    // The tempo of the set is a knob like any other.
    CHECK (b.setTempo (0, 1.02));
    b.load (1, s.add (track (3)), false, Hand::agent);
    s.run (0.1);
    b.press (1, Button::play, 0, Hand::agent);
    CHECK_FALSE (b.setTempo (1, 1.05, Hand::agent));
    b.letGoOfTempo();
    CHECK (b.setTempo (1, 1.05, Hand::agent));
}

TEST_CASE ("What an agent presses at the same time as a person", "[booth][hands]")
{
    BoothStage s;
    s.booth.load (0, s.add (track (1)), false, Hand::agent);
    s.run (0.1);
    s.booth.press (0, Button::cue, 0, Hand::agent);
    s.run (0.2);
    CHECK (s.deck (0).isPlaying);
    s.booth.press (0, Button::cue);
    s.booth.release (0, Button::cue, 0, Hand::agent);
    s.run (0.2);
    CHECK (s.deck (0).isPlaying);
    s.booth.release (0, Button::cue);
    s.run (0.1);
    CHECK_FALSE (s.deck (0).isPlaying);
}

TEST_CASE ("Transport takes a deck from the plan, a knob holds only itself", "[booth][plan]")
{
    PlannedStage s;
    auto& b = s.booth;

    CHECK (b.status (0).track->id == 1);
    CHECK (b.set (deckParam (0, DeckParam::low), 0.3f));
    b.setFilter (0, 0.5f);
    s.tap (0, Button::killHigh);
    s.run (0.2);
    CHECK_FALSE (s.deck (0).isTaken);
    CHECK (s.taken.empty());
    CHECK (s.engine.snapshot().value (deckParam (0, DeckParam::low)) == 0.3f);

    // The deck is taken without a seam and stays in time, and the other one goes on with the plan.
    const Frame from = s.now();
    s.tap (0, Button::loop, 2);
    s.run (4);
    CHECK (s.deck (0).isTaken);
    CHECK (s.taken == std::vector<int> { 0 });
    CHECK (s.deck (0).loopBeats == 4);
    CHECK_FALSE (s.deck (1).isTaken);
    CHECK (worstDistance (s, 1, 0, from) < halfMillisecond);

    b.giveBack (0);
    s.run (0.5);
    CHECK_FALSE (s.deck (0).isTaken);
    CHECK (std::abs (s.seconds (0) - s.seconds (1)) * rate < 1);
}

TEST_CASE ("Every way to touch the transport takes the deck", "[booth][plan]")
{
    const std::vector<std::function<void (Booth&)>> touches {
        [] (Booth& b) { b.press (0, Button::play); },               [] (Booth& b) { b.press (0, Button::cue); },
        [] (Booth& b) { b.press (0, Button::jumpForward, 4); },     [] (Booth& b) { b.press (0, Button::roll, -1); },
        [] (Booth& b) { b.press (0, Button::slip); },               [] (Booth& b) { b.press (0, Button::reverse); },
        [] (Booth& b) { b.press (0, Button::brake); },              [] (Booth& b) { b.press (0, Button::bendUp); },
        [] (Booth& b) { b.press (0, Button::nudgeForward); },       [] (Booth& b) { b.press (0, Button::keyLock); },
        [] (Booth& b) { b.press (0, Button::sync); },               [] (Booth& b) { b.seek (0, 20); },
        [] (Booth& b) { b.scratch (0, 0); },                        [] (Booth& b) { b.setLoop (0, 8, 4); },
        [] (Booth& b) { b.takeDeck (0); }
    };

    for (std::size_t i = 0; i < touches.size(); ++i)
    {
        CAPTURE (i);
        PlannedStage s;
        touches[i] (s.booth);
        s.run (0.1);
        CHECK (s.deck (0).isTaken);
        CHECK_FALSE (s.deck (1).isTaken);
        CHECK (s.taken.size() == 1);
        CHECK (s.booth.status (0).takenBy == Hand::person);
        CHECK_FALSE (s.booth.press (0, Button::play, 0, Hand::agent));
    }
}

TEST_CASE ("Another track on a deck of the plan isn't moved by its lanes", "[booth][plan]")
{
    PlannedStage s;
    auto& b = s.booth;
    CHECK (b.load (0, s.add (track (9))) == Booth::LoadResult::deckIsPlaying);
    CHECK (b.load (0, s.add (track (9)), true) == Booth::LoadResult::started);
    s.run (0.2);
    CHECK (s.deck (0).track == 9);
    CHECK (s.taken == std::vector<int> { 0 });
    s.tap (0, Button::play);
    const Frame from = s.now();
    s.run (3);
    CHECK (worstDistance (s, 1, 0, from + 4096) < halfMillisecond);

    b.giveBack (0);
    s.run (1);
    CHECK (s.deck (0).track == 1);
    CHECK (b.status (0).track->id == 1);
    CHECK (std::abs (s.seconds (0) - s.seconds (1)) * rate < 1);
}

TEST_CASE ("Several threads can press at once", "[booth][hands]")
{
    BoothStage s;
    for (int d = 0; d < 4; ++d)
    {
        s.load (d, track (d + 1));
        s.tap (d, Button::play);
    }

    std::atomic<bool> isOver { false };
    std::vector<std::thread> hands;
    for (int h = 0; h < 3; ++h)
        hands.emplace_back ([&, h]
        {
            for (int i = 0; ! isOver; ++i)
            {
                const auto hand = h == 0 ? Hand::person : Hand::agent;
                const auto button = (Button) (i * 7 % (int) (Button::spinback) + (int) Button::play);
                s.booth.press ((i + h) % 4, button, i % 4, hand);
                s.booth.set (deckParam (i % 4, DeckParam::low), 0.5f, hand);
                (void) s.booth.status (i % 4);
                s.booth.release ((i + h) % 4, button, i % 4, hand);
                std::this_thread::sleep_for (std::chrono::microseconds (200));
            }
        });

    s.run (10);
    isOver = true;
    for (auto& t : hands) t.join();
    s.booth.releaseAll();
    s.run (0.1);

    // The picture that the booth has is that of the engine again.
    for (int d = 0; d < 4; ++d)
        if (! s.booth.status (d).isPreviewing && ! s.deck (d).isScratching)
            CHECK ((s.booth.status (d).playLamp == DeckStatus::Lamp::on) == s.deck (d).isPlaying);
}
