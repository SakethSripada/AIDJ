#include "midi/Message.h"
#include "midi/Pickup.h"
#include "midi/Taper.h"
#include "midi/Values.h"
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cmath>

using namespace spritz;
using namespace spritz::midi;
using Catch::Matchers::WithinAbs;

TEST_CASE ("Messages are told apart by what sent them")
{
    Message m;
    const auto read = [&m] (std::vector<std::uint8_t> b) { return Message::read (b.data(), b.size(), m); };

    REQUIRE (read ({ 0x91, 0x0b, 0x7f }));
    CHECK (m.at == Address { 0x91, 0x0b });
    CHECK (m.value == 127);

    // Both ways of letting go of a note.
    REQUIRE (read ({ 0x81, 0x0b, 0x40 }));
    CHECK (m.at == Address { 0x91, 0x0b });
    CHECK (m.value == 0);
    REQUIRE (read ({ 0x91, 0x0b, 0x00 }));
    CHECK (m.value == 0);

    REQUIRE (read ({ 0xe2, 0x01, 0x40 }));
    CHECK (m.value == 8193);

    CHECK_FALSE (read ({ 0xf8 }));
    CHECK_FALSE (read ({ 0xf0, 0x7e, 0x00, 0xf7 }));
    CHECK_FALSE (read ({ 0xb0, 0x05 }));
    CHECK_FALSE (read ({ 0xb0, 0x85, 0x05 }));
    CHECK_FALSE (read ({ 0xc0, 0x05, 0x00 }));
}

TEST_CASE ("The ends and the middle of a knob are exact")
{
    CHECK (positionOf (0, 127, false) == 0.0f);
    CHECK (positionOf (1, 127, false) == 0.0f);
    CHECK (positionOf (127, 127, false) == 1.0f);
    CHECK (positionOf (126, 127, false) == 1.0f);
    CHECK (positionOf (64, 127, true) == 0.5f);
    CHECK (positionOf (8192, 16383, true) == 0.5f);
    CHECK_THAT (positionOf (64, 127, false), WithinAbs (64.0 / 127, 1e-6));

    for (const int most : { 127, 16383 })
        for (const bool middle : { false, true })
            for (int v = 1; v <= most; ++v)
                REQUIRE (positionOf (v, most, middle) >= positionOf (v - 1, most, middle));

    // An equalizer that is back in the middle changes nothing at all.
    CHECK (toValue (engine::deckParam (0, engine::DeckParam::low), 0.5f) == 1.0f);
}

TEST_CASE ("Every encoding of steps counts right")
{
    struct Case { Encoding encoding; int right, left, right5, left5; };
    for (const auto c : { Case { Encoding::twosComplement, 1, 127, 5, 123 }, Case { Encoding::offset64, 65, 63, 69, 59 },
                          Case { Encoding::signBit, 1, 65, 5, 69 }, Case { Encoding::onesComplement, 1, 126, 5, 122 } })
    {
        INFO (nameOf (c.encoding));
        CHECK (stepsOf (c.right, c.encoding) == 1);
        CHECK (stepsOf (c.left, c.encoding) == -1);
        CHECK (stepsOf (c.right5, c.encoding) == 5);
        CHECK (stepsOf (c.left5, c.encoding) == -5);
        CHECK (findEncoding (nameOf (c.encoding)) == c.encoding);
    }
    CHECK (stepsOf (127, Encoding::onOff) == 1);
    CHECK (stepsOf (0, Encoding::onOff) == -1);
}

TEST_CASE ("The halves of 14 bits make one value, in either order, and never a wrong one")
{
    for (const bool highFirst : { true, false })
    {
        INFO (highFirst);
        HighAndLow h;
        double now = 1;
        int seen = 0;

        for (int v = 0; v < 16384; ++v, now += 0.001)
        {
            const auto first = highFirst ? h.high (v / 128, now) : h.low (v % 128, now);
            if (v > 0) REQUIRE_FALSE (first);
            const auto whole = highFirst ? h.low (v % 128, now + 0.0002) : h.high (v / 128, now + 0.0002);
            REQUIRE (whole);
            REQUIRE (*whole == v);
            ++seen;
        }
        CHECK (seen == 16384);
    }
}

TEST_CASE ("A half that is alone counts after three milliseconds")
{
    HighAndLow h;
    CHECK_FALSE (h.high (100, 1));
    CHECK_FALSE (h.tick (1.002));
    CHECK (h.isWaiting());
    CHECK (h.tick (1.0031) == 12800);
    CHECK_FALSE (h.isWaiting());
    CHECK_FALSE (h.tick (2));
}

TEST_CASE ("Knobs of the hardware and of the window mean the same")
{
    using engine::DeckParam;
    for (const auto p : { DeckParam::low, DeckParam::trim, DeckParam::fader, DeckParam::drums, DeckParam::resonance })
        for (float x = 0; x <= 1; x += 0.05f)
        {
            const auto id = engine::deckParam (0, p);
            INFO (engine::infoFor (id).id << " " << x);
            CHECK_THAT (toPosition (id, toValue (id, x)), WithinAbs (x, 0.001));
        }
}

//==============================================================================
namespace
{
constexpr float step = 1.0f / 127;

/** Moves a hand from one place to another, as a fader sends it, with the value following whenever it is moved. */
struct Hand
{
    Pickup pickup;
    float value = 0;
    double now = 10;
    int jumps = 0;

    Pickup::Answer at (int v)
    {
        now += 0.01;
        const auto a = pickup.move (now, (float) v / 127, value, step);
        if (a.moves)
        {
            if (std::abs (a.position - value) > 0.05f) ++jumps;
            value = a.position;
        }
        return a;
    }

    void slide (int from, int to)
    {
        for (int v = from; v != to; v += to > from ? 1 : -1) at (v);
        at (to);
    }
};
}

TEST_CASE ("A value waits until the fader has got to it")
{
    Hand h;
    h.value = 0.8f;
    h.at (10);                                          // says where it stands after connecting
    h.slide (10, 90);
    CHECK (h.value == 0.8f);
    CHECK (h.pickup.isWaiting());

    h.slide (90, 127);
    CHECK (h.value == 1.0f);
    CHECK (h.jumps == 0);
    CHECK_FALSE (h.pickup.isWaiting());

    // It has it now, however fast it goes.
    h.at (60);
    CHECK_THAT (h.value, WithinAbs (60.0 / 127, 1e-6));
}

TEST_CASE ("A fader that jumps over the value has picked it up")
{
    Hand h;
    h.value = 0.5f;
    h.at (0);
    h.at (20);
    h.at (50);
    CHECK (h.value == 0.5f);
    h.at (80);
    CHECK_THAT (h.value, WithinAbs (80.0 / 127, 1e-6));
}

TEST_CASE ("A value that something else has moved is lost to the fader")
{
    Hand h;
    h.value = 0;
    h.at (0);
    h.slide (0, 60);
    CHECK_THAT (h.value, WithinAbs (60.0 / 127, 1e-6));

    h.now += 5;
    h.value = 0.9f;                                     // the plan
    h.slide (60, 50);
    CHECK (h.value == 0.9f);
}

TEST_CASE ("What a worn fader sends by itself isn't a hand")
{
    Hand h;
    h.value = 0.9f;
    h.at (40);
    for (int i = 0; i < 100; ++i)
    {
        h.now += 1;
        const auto a = h.at (40 + i % 2);
        REQUIRE_FALSE (a.moves);
        REQUIRE_FALSE (a.isTouched);
    }

    // But a hand is noticed before the value moves, so that others leave it alone.
    h.now += 1;
    h.slide (41, 46);
    CHECK (h.at (47).isTouched);
    CHECK (h.value == 0.9f);
}

TEST_CASE ("Catching up moves at once and arrives with the fader")
{
    Hand h;
    h.pickup = Pickup (Takeover::catchUp);
    h.value = 0.8f;
    h.at (20);
    h.slide (20, 40);
    CHECK (h.value > 0.8f);
    CHECK (h.value < 0.9f);
    h.slide (40, 127);
    CHECK_THAT (h.value, WithinAbs (1.0, 0.001));
    CHECK (h.jumps == 0);

    h.value = 0.5f;
    h.now += 5;
    h.slide (127, 0);
    CHECK_THAT (h.value, WithinAbs (0.0, 0.001));
    CHECK (h.jumps == 0);
}
