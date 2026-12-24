#include "Room.h"
#include <random>
#include <thread>

using namespace aidj;
using namespace aidj::session;
using namespace aidj::session::test;
using Kind = LogEntry::Kind;

namespace
{
/** Everything that had been decided at the fence, as beats of the set. */
struct Decided { Frame fence; std::shared_ptr<const plan::Timeline> timeline; };

/** Whether a later timeline tells the same story up to the fence of an earlier one. */
bool isKept (const Decided& before, const plan::Timeline& after)
{
    for (auto& p : before.timeline->places)
    {
        if (p.isLayer || p.start >= before.fence) continue;
        const auto* now = after.find (p.id);
        if (now == nullptr) { if (p.end < before.fence) continue; return false; }
        if (now->track != p.track || std::abs (now->start - p.start) > 1 || now->deck != p.deck) return false;
        for (double beat = p.startBeat; beat < std::min (p.endBeat, before.timeline->tempo.beatAt ((double) before.fence)); beat += 4)
            if (std::abs (now->trackBeatAt (beat) - p.trackBeatAt (beat)) > 0.01) return false;
    }
    return true;
}
}

/** Two hours with an agent that takes its time, says nothing for minutes, and is gone every now and then. */
TEST_CASE ("two hours with a slow agent that vanishes", "[long]")
{
    Room room (40, 64);
    std::mt19937 random (7);
    const auto chance = [&] (double p) { return std::uniform_real_distribution<> (0, 1) (random) < p; };

    room.edit ("add(t1); add(t2)");
    REQUIRE (room->start ({}));

    std::uint64_t connection = room->connect ("claude", "test", Permission::perform);
    double nextStep = 5;
    int next = 3, edits = 0, refused = 0, steppedIn = 0;
    Decided decided { room->fence().frame, room->state()->timeline };
    int revision = room->state()->revision;

    while (room.now() < 7200)
    {
        room.play (1);

        const auto s = room->state();
        if (s->revision != revision)
        {
            INFO ("at " << room.now() << " s, " << s->history.back().author << ": " << s->history.back().label);
            REQUIRE (isKept (decided, *s->timeline));
            revision = s->revision;
        }
        decided = { room->fence().frame, room->state()->timeline };
        REQUIRE (s->mode == Mode::playing);

        if (room.now() < nextStep) continue;
        const double delays[] = { 5, 20, 60 };
        nextStep = room.now() + delays[random() % 3];
        if (chance (0.04)) nextStep = room.now() + 300 + (double) (random() % 400);

        if (chance (0.05)) { room->disconnect (connection); connection = 0; nextStep += 60; continue; }
        if (connection == 0) connection = room->connect ("claude", "test", Permission::perform);

        // It plans on, or thinks again about what it has planned.
        EditRequest r;
        r.by = room->actor (connection);
        r.shiftIfLate = chance (0.7);
        const auto& items = room->state()->plan->items;
        if (room->runwaySeconds() < 250) r.script = "add(t" + std::to_string (next++ % 40 + 1) + ")";
        else if (! room->state()->plan->mixes.empty() && chance (0.5)) r.script = "x" + std::to_string (room->state()->plan->mixes.back().id) + ".at = " + std::to_string (17 + 8 * (random() % 5));
        else r.script = "i" + std::to_string (items.back().id) + ".gain = " + std::to_string (-(int) (random() % 4));
        room->edit (r) ? ++edits : ++refused;
    }

    for (auto& e : room.log (Kind::autopilot)) if (e.text == "steps in") ++steppedIn;
    std::string problems;
    // Two hours pass here in seconds, so a busy computer says nothing about the program.
    for (auto& e : room.log (Kind::problem)) if (e.text.find ("too slow for a moment") == std::string::npos) problems += e.text + "\n";
    INFO (edits << " edits, " << refused << " refused, the autopilot stepped in " << steppedIn << " times\n" << problems);
    CHECK (room.longestSilence < 0.35);
    CHECK (edits > 50);
    CHECK (steppedIn >= 2);
    CHECK (room.log (Kind::autopilot).size() > (std::size_t) steppedIn);
    CHECK (problems.empty());
}

TEST_CASE ("two agents and a person edit at random, and no change is lost")
{
    Room room;
    room.edit ("add(t1); add(t2); add(t3); add(t4); add(t5); add(t6)");
    const auto start = *room->state()->plan;
    REQUIRE (room->start ({}));

    struct Editor { Actor who; int edits = 0, undone = 0; std::string failure {}; };
    std::vector<Editor> editors (3);
    editors[1].who = { "claude", Permission::perform, false, 1 };
    editors[2].who = { "gemini", Permission::perform, false, 2 };
    std::atomic<bool> isOver { false };
    std::vector<std::thread> threads;

    for (std::size_t n = 0; n < editors.size(); ++n)
        threads.emplace_back ([&, n]
        {
            auto& e = editors[n];
            std::mt19937 random ((unsigned) n + 1);

            for (int i = 0; i < 150 && e.failure.empty(); ++i)
            {
                const auto s = room->state();
                const auto& items = s->plan->items;
                const auto& item = items[2 + random() % (items.size() - 2)];
                const int gain = -(int) (random() % 12);
                EditRequest r;
                r.by = e.who;
                r.base = s->revision;
                r.label = "gain " + std::to_string (gain);
                r.script = "i" + std::to_string (item.id) + ".gain = " + std::to_string (gain);

                if (const auto done = room->edit (r))
                {
                    if (! done->changes.empty()) ++e.edits;
                    if (random() % 3 == 0 && room->undo (e.who)) ++e.undone;
                }
                else if (done.error().message.find ("chang") == std::string::npos) e.failure = done.error().message;
                if (random() % 5 == 0) std::this_thread::yield();
            }
        });

    std::thread watcher ([&] { while (! isOver) { const auto s = room->state(); if (s->revision != s->history.back().number) isOver = true; std::this_thread::yield(); } });
    for (int i = 0; i < 40; ++i) room.play (0.1);
    for (auto& t : threads) t.join();
    isOver = true;
    watcher.join();

    int accepted = 1;
    for (auto& e : editors)
    {
        INFO (e.who.name << ": " << e.edits << " edits, " << e.undone << " undone");
        CHECK (e.failure.empty());
        CHECK (e.edits > 10);
        accepted += e.edits + e.undone;
    }
    CHECK (room->state()->revision == accepted);

    CHECK ((int) room.log (Kind::edited).size() == accepted);

    // And a person can take all of it back, to the plan before anybody touched it.
    room.play (0.5);
    int steps = 0;
    std::string refusal;
    while (++steps < 1000 && ! areSame (*room->state()->plan, start))
        if (const auto done = room->undo ({}); ! done) { refusal = done.error().message; break; }
    INFO (steps << " steps, " << refusal);
    CHECK (areSame (*room->state()->plan, start));
    CHECK (room.longestSilence < 0.3);
}
