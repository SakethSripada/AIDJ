#include "booth/BoothStage.h"
#include "midi/BoothDesk.h"
#include "midi/Controllers.h"
#include "midi/Taper.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <cmath>
#include <map>

using namespace spritz;
using namespace spritz::midi;
using booth::test::BoothStage;
using Catch::Matchers::WithinAbs;

namespace
{
/** A DDJ-400 on the real booth and engine, which are rendered between the messages. */
struct Set
{
    BoothStage stage;
    BoothDesk desk { stage.booth, stage.engine, {} };
    Controllers controllers { desk, "" };
    double now = 1;
    std::map<Address, int> lamps;

    Set()
    {
        stage.load (0, { .id = 1, .bpm = 120, .cues = { { 0, 8, 0, {}, 0 } } });
        stage.load (1, { .id = 2, .bpm = 126 });
        controllers.connect ("a", "DDJ-400");
        run (0.5);
    }

    void send (std::uint8_t status, std::uint8_t number, int value) { controllers.receive ("a", Bytes { status, number, (std::uint8_t) value }, now); }
    void tap (std::uint8_t status, std::uint8_t number)             { send (status, number, 127); send (status, number, 0); }

    void run (double seconds)
    {
        for (const auto end = now + seconds; now < end;)
        {
            stage.runFrames (booth::test::blockFrames);
            for (int i = 0; i < 10; ++i)
            {
                now += (double) booth::test::blockFrames / booth::test::rate / 10;
                controllers.tick (now);
            }
            for (auto& bytes : controllers.output ("a", now))
            {
                Message m;
                if (Message::read (bytes.data(), bytes.size(), m)) lamps[m.at] = m.value;
            }
        }
    }
};
}

TEST_CASE ("A controller plays the real booth, and its lamps follow")
{
    Set s;
    CHECK (s.lamps[{ 0x9f, 0x00 }] == 127);
    CHECK (s.lamps[{ 0x97, 0x00 }] == 127);
    CHECK (s.lamps[{ 0x97, 0x01 }] == 0);

    s.tap (0x90, 0x0b);
    s.run (1);
    CHECK (s.stage.deck (0).isPlaying);
    CHECK (s.lamps[{ 0x90, 0x0b }] == 127);

    s.tap (0x97, 0x00);
    s.run (0.5);
    CHECK (s.stage.seconds (0) > 8);
    CHECK (s.stage.seconds (0) < 9);

    s.tap (0x97, 0x62);                                 // a loop of one beat
    s.run (0.5);
    CHECK_THAT (s.stage.deck (0).loopBeats, WithinAbs (1, 1e-6));
    CHECK (s.lamps[{ 0x97, 0x62 }] == 127);
    CHECK (s.lamps[{ 0x97, 0x63 }] == 0);
    s.tap (0x90, 0x4d);
    s.run (0.2);
    CHECK (s.stage.deck (0).loopBeats == 0);
    CHECK (s.lamps[{ 0x97, 0x62 }] == 0);
}

TEST_CASE ("The record under the hand keeps its place in the real engine")
{
    Set s;
    s.tap (0x90, 0x0b);
    s.run (4);

    s.send (0x90, 0x36, 127);
    s.run (0.3);
    const auto touched = s.stage.seconds (0);
    CHECK (s.stage.deck (0).isScratching);

    const auto turn = [&] (int ticks)
    {
        for (int i = 0; i < std::abs (ticks); ++i)
        {
            s.send (0xb0, 0x22, ticks > 0 ? 65 : 63);
            if (i % 8 == 7) s.run (0.01);
        }
        s.run (0.6);
    };

    // One tick of this wheel is 2.5 ms of music.
    turn (360);
    CHECK_THAT (s.stage.seconds (0), WithinAbs (touched + 0.9, 0.005));
    turn (-360);
    CHECK_THAT (s.stage.seconds (0), WithinAbs (touched, 0.005));
    for (int i = 0; i < 5; ++i) turn (90), turn (-90);
    CHECK_THAT (s.stage.seconds (0), WithinAbs (touched, 0.005));

    s.send (0x90, 0x36, 0);
    s.run (0.5);
    CHECK_FALSE (s.stage.deck (0).isScratching);
    CHECK (s.stage.deck (0).isPlaying);
}

TEST_CASE ("Unplugging in the middle of a scratch leaves the deck playing")
{
    Set s;
    s.tap (0x90, 0x0b);
    s.run (1);
    s.send (0x90, 0x36, 127);
    s.send (0x90, 0x47, 127);
    s.run (0.2);
    s.controllers.disconnect ("a");
    s.stage.run (0.5);
    CHECK_FALSE (s.stage.deck (0).isScratching);
    CHECK (s.stage.deck (0).isPlaying);
    CHECK (s.stage.deck (0).rate > 0);
}

TEST_CASE ("Faders of a controller move the values of the engine")
{
    Set s;
    const auto fader = engine::deckParam (0, engine::DeckParam::fader);
    for (int v = 127; v >= 64; --v)
    {
        s.send (0xb0, 0x13, v);
        s.send (0xb0, 0x33, 0);
        s.run (0.01);
    }
    CHECK_THAT (s.stage.engine.snapshot().value (fader), WithinAbs (toValue (fader, 8192.0f / 16383), 0.01));

    // The tempo fader goes from 8 % slower to 8 % faster, or whatever the range is, through no change in the middle.
    s.send (0xb0, 0x00, 64); s.send (0xb0, 0x20, 0);
    s.run (0.05);
    for (int v = 64; v < 128; ++v) { s.send (0xb0, 0x00, v); s.send (0xb0, 0x20, 127); s.run (0.01); }
    const auto status = s.stage.booth.status (0);
    CHECK_THAT (status.tempo, WithinAbs (1 + status.tempoRange, 0.0001));
}
