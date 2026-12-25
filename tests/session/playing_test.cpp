#include "Room.h"
#include <algorithm>
#include <cmath>

using namespace spritz;
using namespace spritz::session;
using namespace spritz::session::test;
using Kind = LogEntry::Kind;

namespace
{
std::string ref (const Room& room, std::size_t i)       { return "i" + std::to_string (room.session->state()->plan->items[i].id); }

/** The place that is heard now. */
const plan::Timeline::Place* heard (Room& room)
{
    const auto frame = room->engine().snapshot().frame;
    const plan::Timeline::Place* last = nullptr;
    static std::shared_ptr<const State> state;          // keeps what is returned
    state = room->state();
    for (auto& p : state->timeline->places) if (p.start <= frame) last = &p;
    return last;
}
}

TEST_CASE ("a set starts, mixes from track to track, and tells about it")
{
    Room room;
    CHECK (! room->start ({ "claude", Permission::suggest, false, 1 }));
    room.edit ("add(t1); add(t2); add(t3)");
    CHECK (room->runwaySeconds() > 200);
    REQUIRE (room->start ({}));
    CHECK (! room->start ({}));
    room.play (1);
    CHECK (room.peak > 0.1f);

    const auto wanted = room->runwaySeconds();
    REQUIRE (room.playUntil ([&] { return room.log (Kind::mixBegan).size() == 2; }, wanted));
    CHECK (room.log (Kind::itemBegan).size() == 3);
    CHECK (room.longestSilence < 0.3);

    REQUIRE (room->stop ({}));
    room.play (4);
    room.longestSilence = 0;
    room.play (3);
    CHECK (room.longestSilence > 2.5);
    CHECK (room->state()->mode == Mode::idle);
    CHECK (room.log (Kind::setEnded).size() == 1);
    CHECK (room->library().history().size() >= 2);
    CHECK (room.problems() == "");
}

TEST_CASE ("a set that starts while the last one fades out begins with its own first track")
{
    Room room;
    room.edit ("add(t1)");
    REQUIRE (room->start ({}));
    room.play (5);
    REQUIRE (heard (room)->track == 1);

    REQUIRE (room->stop ({}));
    room.play (0.2);
    room.edit ("remove(i1); add(t2)");
    REQUIRE (room->start ({}));
    CHECK (room->state()->mode == Mode::playing);
    room.play (6);
    CHECK (heard (room)->track == 2);
    CHECK (room->state()->plan->items.size() == 1);
    CHECK (room.log (Kind::taken).empty());
    CHECK (room.problems() == "");
}

TEST_CASE ("nothing changes before the fence, and an edit behind it is heard")
{
    Room room;
    room.edit ("add(t1); add(t2); add(t3)");
    REQUIRE (room->start ({}));
    room.play (20);

    const auto fence = room->fence();
    const auto before = room->state()->timeline->tempo.beatAt ((double) fence.frame);
    CHECK (std::abs (before - fence.beat) < 1.0e-6);
    CHECK (fence.frame > room->engine().snapshot().frame);
    CHECK ((double) (fence.frame - room->engine().snapshot().frame) / 44100 < 3);

    EditRequest late;
    late.script = "x" + std::to_string (room->state()->plan->mixes[0].id) + ".at = 5";
    CHECK (room.failedEdit (late).find ("late") != std::string::npos);

    late.shiftIfLate = true;
    CHECK (room.failedEdit (late).empty());
    const auto mix = room->state()->timeline->mixes[0];
    CHECK (mix.start >= fence.frame);
    REQUIRE (room.playUntil ([&] { return room.log (Kind::mixBegan).size() == 1; }, 60));
    CHECK (room.problems() == "");
    CHECK (room.longestSilence < 0.3);
}

TEST_CASE ("the autopilot steps in when the plan runs out, and hands back to whoever plans on")
{
    Room room;
    room.edit ("add(t1)");
    REQUIRE (room->start ({}));
    REQUIRE (room.playUntil ([&] { return room->state()->autopilotIsPlaying; }, 130));
    CHECK (room->state()->plan->items.size() >= 2);
    CHECK (room->state()->plan->items.back().isAutomatic);
    CHECK (room.log (Kind::runwayShort).size() >= 1);

    const Actor claude { "claude", Permission::perform, false, 1 };
    room.edit ("add(t9)", claude);
    CHECK (! room->state()->autopilotIsPlaying);
    room.play (200);
    CHECK (room.longestSilence < 0.3);
    CHECK (room->runwaySeconds() > 0);
}

TEST_CASE ("an empty plan begins with what the autopilot chooses")
{
    Room room;
    REQUIRE (room->start ({}));
    REQUIRE (room.playUntil ([&] { return room.peak > 0.1f; }, 5));
    room.play (260);
    CHECK (room->state()->plan->items.size() >= 3);
    CHECK (room.longestSilence < 0.3);

    Room other;
    other->setAutopilot (false);
    CHECK (! other->start ({}));
}

TEST_CASE ("without an autopilot the last track is repeated and never silent")
{
    Room room (3, 32);
    room->setAutopilot (false);
    room.edit ("add(t1)");
    REQUIRE (room->start ({}));
    room.play (150);
    CHECK (room.longestSilence < 0.3);
}

TEST_CASE ("a track that can't be loaded is left out, and the music goes on")
{
    Room room;
    room.edit ("add(t1)");
    REQUIRE (room->start ({}));
    room.play (2);
    room.cantLoad = true;
    room.edit ("add(t2); add(t3)");
    room.play (150);
    CHECK (room.longestSilence < 0.3);
    CHECK (room.log (Kind::problem).size() >= 1);
    room.cantLoad = false;
    room.play (150);
    CHECK (room.longestSilence < 0.3);
}

TEST_CASE ("a pause holds the set and it goes on where it was")
{
    Room room;
    room.edit ("add(t1); add(t2)");
    REQUIRE (room->start ({}));
    room.play (10);
    REQUIRE (room->pause (true, {}));
    room.play (1);
    const auto at = room->engine().snapshot().frame;
    room.play (5);
    CHECK (room->engine().snapshot().frame == at);
    REQUIRE (room->pause (false, {}));
    room.play (5);
    CHECK (room->engine().snapshot().frame > at + 4 * 44100);
    CHECK (room.problems() == "");
}

TEST_CASE ("skipping goes to the next track within some bars")
{
    Room room;
    room.edit ("add(t1); add(t2)");
    REQUIRE (room->start ({}));
    room.play (10);
    REQUIRE (room->skipToNext ({}, "cut"));
    CHECK (room.playUntil ([&] { return heard (room)->track == 2; }, 40));

    // Without a next one, there is one now.
    room.play (5);
    REQUIRE (room->skipToNext ({}));
    CHECK (room.playUntil ([&] { return heard (room)->track != 2; }, 40));
    CHECK (room.longestSilence < 0.6);
}

TEST_CASE ("a track can be kept for longer")
{
    Room room;
    room.edit ("add(t1); add(t2)");
    REQUIRE (room->start ({}));
    room.play (10);
    const auto end = room->state()->timeline->places.front().endBeat;
    REQUIRE (room->keepPlaying (16, {}));
    CHECK (room->state()->timeline->places.front().endBeat >= end + 63);
    room.play (30);
    CHECK (room.longestSilence < 0.3);
}

TEST_CASE ("a person takes over, plays on, and the plan goes on at a phrase of what plays")
{
    Room room;
    room.keepsSound = true;
    room.edit ("add(t1); add(t2); add(t3)");
    REQUIRE (room->start ({}));
    room.play (15);
    room->takeOver();
    CHECK (room->state()->mode == Mode::handsOn);
    const auto fence = room->fence().frame;
    room.play (12);
    CHECK (room->fence().frame == fence);
    CHECK (room.longestSilence < 0.3);

    // While a person plays, agents only propose.
    const auto agent = room->connect ("claude", "test", Permission::full);
    CHECK (room->actor (agent).permission == Permission::suggest);

    room->giveBack();
    room.play (0.2);
    CHECK (room->state()->giveBackBeat > room->engine().snapshot().beat);
    REQUIRE (room.playUntil ([&] { return room->state()->mode == Mode::playing; }, 40));
    CHECK (heard (room)->track == 1);
    CHECK (room->state()->plan->items.size() == 3);
    CHECK (room->actor (agent).permission == Permission::full);

    // The beat went on: every kick is one beat after the one before.
    const auto beat = (std::size_t) std::lround (44100 * 60 / room->engine().snapshot().bpm);
    std::vector<std::size_t> kicks;
    for (std::size_t i = 44100 * 5; i + 2000 < room.sound.size(); ++i)
    {
        if (std::abs (room.sound[i]) < 0.33f || (! kicks.empty() && i < kicks.back() + beat / 2)) continue;
        kicks.push_back (i);
    }
    REQUIRE (kicks.size() > 40);
    std::size_t worst = 0;
    for (std::size_t i = 1; i < kicks.size(); ++i)
    {
        const auto gap = kicks[i] - kicks[i - 1];
        worst = std::max (worst, gap > beat ? gap - beat : beat - gap);
    }
    CHECK (worst < 200);
    room.play (120);
    CHECK (room.longestSilence < 0.3);
    CHECK (room.problems() == "");
}

TEST_CASE ("what a person loads by hand becomes part of the plan when it is given back")
{
    Room room;
    room.edit ("add(t1); add(t2); add(t3)");
    REQUIRE (room->start ({}));
    room.play (15);
    room->takeOver();
    REQUIRE (room->booth().load (2, room->library().find (7)) == booth::Booth::LoadResult::started);
    room.play (0.5);
    room->booth().press (2, booth::Button::play);
    room.play (2);
    for (int deck : { 0, 1, 3 }) if (room->engine().snapshot().decks[(std::size_t) deck].isPlaying) room->booth().press (deck, booth::Button::play);
    room.play (4);
    room->giveBack();
    REQUIRE (room.playUntil ([&] { return room->state()->mode == Mode::playing; }, 40));
    CHECK (room->state()->plan->items.front().track == 7);
    CHECK (room->state()->plan->items.size() == 3);
    CHECK (heard (room)->track == 7);
    room.play (150);
    CHECK (room.longestSilence < 0.6);
}

TEST_CASE ("a set goes on after the program was killed")
{
    Room room;
    room.edit ("add(t1); add(t2); add(t3)");
    room->setNotes ("build slowly");
    REQUIRE (room->start ({}));
    room.play (130);
    const auto track = heard (room)->track;
    const auto revision = room->state()->revision;
    const auto lastEvent = room->state()->lastEvent;
    room.crash();
    room.restart();

    const auto s = room->state();
    CHECK (s->mode == Mode::paused);
    CHECK (s->notes == "build slowly");
    CHECK (s->revision > revision);
    CHECK (s->lastEvent > lastEvent);
    REQUIRE (! s->plan->items.empty());
    CHECK (s->plan->items.front().track == track);

    room.play (5);
    CHECK (room->snapshot().beat == s->timeline->places.front().startBeat);

    room.peak = 0;
    REQUIRE (room->pause (false, {}));
    room.play (3);
    CHECK (room.peak > 0.1f);
    CHECK (heard (room)->track == track);

    // Ending it on purpose leaves nothing to go on with, but the plan is still there.
    REQUIRE (room->stop ({}));
    room.session.reset();
    room.restart();
    CHECK (room->state()->mode == Mode::idle);
    CHECK (! room->state()->plan->items.empty());
}
