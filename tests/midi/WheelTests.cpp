#include "Fakes.h"
#include <algorithm>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cmath>

using namespace spritz;
using namespace spritz::midi;
using namespace spritz::midi::test;
using Catch::Matchers::WithinAbs;

namespace
{
const std::string jog = R"({ "name": "x", "ticksPerTurn": 720, "controls": [
    { "midi": "90 3F", "do": "shift" }, { "midi": "90 17", "do": "vinyl", "deck": "left" },
    { "midi": "90 36", "do": "wheelTouch", "deck": "left" },
    { "midi": "B0 22", "do": "wheel", "as": "offset64", "deck": "left" },
    { "midi": "B0 21", "do": "wheelRim", "as": "offset64", "deck": "left" } ] })";

/** Turns the wheel evenly, one tick at a time. */
void turn (Rig& r, int ticks, double seconds, const char* control = "B0 22")
{
    const auto step = seconds / std::abs (ticks);
    double owed = 0;
    for (int i = 0; i < std::abs (ticks); ++i)
    {
        r.send (std::string (control) + (ticks > 0 ? " 41" : " 3F"));
        for (owed += step; owed >= 0.001; owed -= 0.001) r.pass (0.001);
    }
}

/** Back and forth ten times. Returns the furthest place. */
double strokes (Rig& r)
{
    double furthest = 0;
    for (int i = 0; i < 10; ++i)
    {
        turn (r, 180, 0.15);
        for (int k = 0; k < 150; ++k) r.pass (0.001), furthest = std::max (furthest, r.desk.decks[0].seconds);
        turn (r, -180, 0.15);
    }
    return furthest;
}
}

TEST_CASE ("A touched record goes where the hand goes, and back to the same spot")
{
    Rig r (jog);
    r.desk.decks[0].isPlaying = true;
    r.send ("90 36 7F");
    CHECK (r.desk.isScratching[0]);
    r.pass (0.2);
    CHECK (r.desk.decks[0].seconds == 60);              // touching alone moves nothing

    turn (r, 720, 1.8);
    r.pass (0.5);
    CHECK_THAT (r.desk.decks[0].seconds, WithinAbs (61.8, 0.001));
    CHECK (r.desk.rates[0] == 0);

    turn (r, -720, 0.7);
    r.pass (0.5);
    CHECK_THAT (r.desk.decks[0].seconds, WithinAbs (60, 0.0005));

    // Many strokes add up to nothing.
    for (int i = 0; i < 20; ++i) turn (r, 90, 0.08), turn (r, -90, 0.12);
    r.pass (0.6);
    CHECK_THAT (r.desk.decks[0].seconds, WithinAbs (60, 0.001));
}

TEST_CASE ("A deck that reports late is still moved to the right place")
{
    Rig r (jog);
    r.desk.lateBy = 25;

    // Touching a record that plays stops it, and doesn't take it back to what was reported last.
    r.desk.decks[0].isPlaying = true;
    r.pass (0.1);
    const auto touched = r.desk.decks[0].seconds;
    r.send ("90 36 7F");
    r.pass (0.5);
    CHECK (r.desk.decks[0].seconds == touched);
    r.send ("90 36 00");
    r.pass (0.1);

    r.desk.decks[0].isPlaying = false;
    r.desk.decks[0].seconds = 60;
    r.pass (0.1);
    r.send ("90 36 7F");
    const auto furthest = strokes (r);

    Rig other (jog);
    other.send ("90 36 7F");
    CHECK_THAT (furthest, WithinAbs (strokes (other), 0.003));
    r.pass (0.6);
    CHECK_THAT (r.desk.decks[0].seconds, WithinAbs (60, 0.001));
}

TEST_CASE ("A steady turn sounds steady")
{
    Rig r (jog);
    r.send ("90 36 7F");
    turn (r, 400, 1);
    float least = 100, most = -100;
    for (int i = 0; i < 400; ++i)
    {
        r.send ("B0 22 41");
        for (int k = 0; k < (i % 2 ? 2 : 3); ++k)
        {
            r.pass (0.001);
            least = std::min (least, r.desk.rates[0]);
            most = std::max (most, r.desk.rates[0]);
        }
    }
    CHECK_THAT (least, WithinAbs (1, 0.05));
    CHECK_THAT (most, WithinAbs (1, 0.05));
}

TEST_CASE ("A record that is let go while it spins goes on until it is slow")
{
    Rig r (jog);
    r.send ("90 36 7F");
    turn (r, 720, 0.6);
    r.send ("90 36 00");
    CHECK (r.desk.isScratching[0]);
    turn (r, 200, 0.3);
    CHECK (r.desk.isScratching[0]);
    r.pass (0.3);
    CHECK_FALSE (r.desk.isScratching[0]);
    CHECK (r.desk.take().find ("endScratch") != std::string::npos);

    // Let go at rest, the deck has it back within 50 ms.
    r.send ("90 36 7F");
    r.pass (0.5);
    r.send ("90 36 00");
    r.pass (0.05);
    CHECK_FALSE (r.desk.isScratching[0]);
}

TEST_CASE ("The rim pushes a playing deck by an amount, not a speed")
{
    for (const double seconds : { 0.05, 1.0 })
    {
        Rig r (jog);
        r.desk.decks[0].isPlaying = true;
        turn (r, 180, seconds, "B0 21");
        CHECK_THAT (r.desk.nudged[0], WithinAbs (0.036 * 2, 1e-6));         // 36 ms at 120 BPM
        CHECK_FALSE (r.desk.isScratching[0]);

        r.send ("90 3F 7F");
        turn (r, -180, seconds, "B0 21");
        CHECK_THAT (r.desk.nudged[0], WithinAbs (0.027 * 2, 1e-6));
    }
}

TEST_CASE ("On a deck that stands the wheel searches")
{
    Rig r (jog);
    turn (r, 720, 0.5, "B0 21");
    CHECK_THAT (r.desk.decks[0].seconds, WithinAbs (61.8, 1e-6));
    r.pass (1);
    r.send ("90 3F 7F");
    turn (r, 720, 0.5, "B0 21");
    CHECK_THAT (r.desk.decks[0].seconds, WithinAbs (65.8, 1e-6));           // 8 beats
    turn (r, -720 * 20, 2, "B0 21");
    CHECK (r.desk.decks[0].seconds == 0);
}

TEST_CASE ("Without vinyl the top of the wheel does what the rim does")
{
    Rig r (jog);
    r.desk.decks[0].isPlaying = true;
    r.send ("90 17 7F");
    r.send ("90 36 7F");
    CHECK_FALSE (r.desk.isScratching[0]);
    turn (r, 90, 0.2);
    CHECK_THAT (r.desk.nudged[0], WithinAbs (0.036, 1e-6));
}

TEST_CASE ("A record is not held forever by a message that got lost")
{
    Rig r (jog);
    r.send ("90 36 7F");
    r.pass (20);
    CHECK (r.desk.isScratching[0]);
    r.pass (11);
    CHECK_FALSE (r.desk.isScratching[0]);
}
