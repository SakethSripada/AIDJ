#include "Room.h"
#include <cmath>
#include <numeric>

using namespace spritz;
using namespace spritz::session;
using namespace spritz::session::test;

namespace
{
const std::string soundFolder = SPRITZ_SAMPLES;

/** Presses a pad of a deck that nobody else plays, and says how loud it gets in the next seconds. */
struct SampleRoom : Room
{
    SampleRoom() : Room (4)
    {
        options.sampleFolder = soundFolder;
        session.reset();
        restart();
        REQUIRE (playUntil ([this] { return session->pads().pads()[0].isReady && session->pads().pads()[8].isReady; }, 10));
    }

    bool sounds (int slot)                      { return (session->engine().snapshot().samplesPlaying >> slot & 1u) != 0; }
};
}

TEST_CASE ("The pads of the sampler come with sounds, and play once, on and on, or as long as they are held")
{
    SampleRoom room;
    auto& pads = room->pads();
    CHECK (pads.pads()[0].name == "Impact");
    CHECK (pads.pads()[8].beats == 16);

    REQUIRE (pads.press (0));
    pads.release (0);
    room.play (0.1);
    CHECK (room.sounds (0));
    CHECK (room.peak > 0.05f);
    CHECK (room.playUntil ([&] { return ! room.sounds (0); }, 20));

    auto pad = pads.pads()[0];
    pad.mode = SamplePad::Mode::loop;
    pads.put (0, pad);
    REQUIRE (pads.press (0));
    pads.release (0);
    room.play (12);
    CHECK (room.sounds (0));                    // longer than the sound itself
    REQUIRE (pads.press (0));
    room.play (0.5);
    CHECK_FALSE (room.sounds (0));

    pad.mode = SamplePad::Mode::hold;
    pads.put (0, pad);
    REQUIRE (pads.press (0));
    room.play (0.2);
    CHECK (room.sounds (0));
    pads.release (0);
    room.play (0.5);
    CHECK_FALSE (room.sounds (0));
}

TEST_CASE ("What lies on the pads is there the next time, and a file that is gone says so")
{
    SampleRoom room;
    SamplePad mine;
    mine.sound = "siren";
    mine.name = "Mine";
    mine.gain = 0.5f;
    mine.mode = SamplePad::Mode::hold;
    room->pads().put (3, mine);
    room->pads().clear (4);
    room->pads().put (5, { "/nowhere/at all.wav", "Gone" });
    room.session.reset();
    room.restart();

    auto now = room->pads().pads();
    CHECK (now[3].sound == "siren");
    CHECK (now[3].name == "Mine");
    CHECK (now[3].gain == 0.5f);
    CHECK (now[3].mode == SamplePad::Mode::hold);
    CHECK (now[4].sound.empty());
    CHECK_FALSE (room->pads().press (4));
    CHECK (room.playUntil ([&] { return ! room->pads().pads()[5].problem.empty(); }, 5));
    CHECK_FALSE (room->pads().press (5));

    room->pads().reset();
    CHECK (room->pads().pads()[4].name == "Air horn");
}

TEST_CASE ("The loop of a deck becomes a sample that plays in time")
{
    SampleRoom room;
    auto& booth = room->booth();
    CHECK_FALSE (room->catchLoop (0, 12));      // nothing is loaded

    REQUIRE (booth.load (0, room->library().find (1)) == booth::Booth::LoadResult::started);
    room.play (0.5);
    booth.press (0, booth::Button::play);
    booth.release (0, booth::Button::play);
    room.play (6);
    REQUIRE (room->catchLoop (0, 12));
    REQUIRE (room.playUntil ([&] { return room->pads().pads()[12].isReady; }, 5));
    const auto pad = room->pads().pads()[12];
    CHECK (pad.mode == SamplePad::Mode::loop);
    CHECK (pad.beats == booth::beatsOf (booth.status (0).loopPower));

    // By itself, it is as loud as the track was.
    booth.press (0, booth::Button::play);
    room.play (3);
    CHECK_FALSE (room->engine().snapshot().decks[0].isPlaying);
    room.peak = 0;
    REQUIRE (room->pads().press (12));
    room.play (4);
    CHECK (room.peak > 0.2f);
    CHECK (room.peak < 1.0f);

    // The next one of the same track gets another name.
    REQUIRE (room->catchLoop (0, 13));
    CHECK (room->pads().pads()[13].sound != pad.sound);
}
