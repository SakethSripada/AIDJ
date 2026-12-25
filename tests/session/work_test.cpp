#include "Room.h"
#include "session/plan/PlanJson.h"
#include "session/work/Sounds.h"
#include <fstream>
#include <nlohmann/json.hpp>
#include <thread>

using namespace spritz;
using namespace spritz::session;
using namespace spritz::session::test;
using Kind = LogEntry::Kind;

TEST_CASE ("a plan survives being written down")
{
    Room room;
    room.edit ("add(t1); add(t2, key=2); add(t3)");
    auto plan = *room->state()->plan;
    plan.items[0].loops = { { 8, 4, 3 } };
    plan.items[1].skips = { { 16, 24 } };
    plan.mixes[0].tempo = plan::Curve { 122, { { 0, 8, 125, plan::Curve::Shape::smooth } } };
    plan.mixes[1].intended = { "bass gap" };
    plan::Layer layer;
    layer.id = 90;
    layer.over = plan.items[0].id;
    layer.atBar = 12;
    layer.track = 5;
    layer.lanes = { { "vocals", { 0, { { 0, 4, 1, plan::Curve::Shape::glide } } }, false } };
    plan.layers = { layer };
    plan.hits = { plan::Hit { 91, plan.items[0].id, 4, "impact", -3, true, "you" } };
    const auto text = toJson (plan).dump();
    const auto back = planFromJson (nlohmann::json::parse (text));
    REQUIRE (back);
    CHECK (*back == plan);
    CHECK (! planFromJson (nlohmann::json::parse (R"({"items": 3})")));
}

TEST_CASE ("sounds are kept as long as there is room, and what is needed always")
{
    struct Tracks final : TrackSource
    {
        TrackRef find (TrackId id) const override { auto t = std::make_shared<Track>(); t->id = id; t->seconds = 10; return t; }
    } tracks;

    Workers workers (0, Workers::Urgency::normal);
    int loads = 0;
    const std::int64_t one = 10 * 44100 * 4;
    Sounds sounds ({ tracks, [&] (const Track& t) -> Result<AssetRef> { ++loads; if (t.id == 9) return Error { "broken" }; return groove (120, t.seconds, 200); }, 44100, 3 * one, {} }, workers);

    for (const TrackId id : { 1, 2, 3, 4 }) REQUIRE (sounds.load (id));
    CHECK (sounds.bytes() <= 3 * one);
    CHECK (sounds.find (1) == nullptr);
    CHECK (sounds.find (4) != nullptr);

    sounds.want ({ 1, 2, 3, 4, 5 }, {});
    while (workers.runOne()) {}
    CHECK (sounds.find (1) != nullptr);
    CHECK (sounds.find (2) != nullptr);
    CHECK (sounds.find (3) != nullptr);
    CHECK (sounds.find (5) == nullptr);
    CHECK (loads <= 5);

    CHECK (! sounds.load (9));
    CHECK (sounds.problem (9) == "broken");
}

TEST_CASE ("agents only get at folders that a person has opened")
{
    Room room;
    Folder folder;
    const Actor agent { "claude", Permission::full, false, 1 };
    const auto problemOf = [&] (int id) { for (auto& j : room->state()->jobs) if (j.id == id) return j.problem; return std::string ("no job"); };
    const auto finish = [&] { for (int i = 0; i < 5; ++i) room->step(); };

    const auto refused = room->import ({ folder / "" }, agent);
    finish();
    CHECK (! problemOf (refused).empty());

    room->openFolder (folder / "music");
    const auto sneaky = room->import ({ folder / "music/../secret" }, agent);
    const auto similar = room->import ({ folder / "music and more" }, agent);
    finish();
    CHECK (! problemOf (sneaky).empty());
    CHECK (! problemOf (similar).empty());

    std::filesystem::create_directories (folder / "music/new");
    const auto fine = room->import ({ folder / "music/new" }, agent);
    finish();
    CHECK (problemOf (fine).empty());
}

TEST_CASE ("a set is rendered to a file that is as long as it is planned")
{
    Room room (6, 32);
    Folder folder;
    room.edit ("add(t1); add(t2); add(t3)");
    const double seconds = room->runwaySeconds();
    const auto file = folder / "set.wav";
    const int job = room->exportSet (file, {});
    for (int i = 0; i < 5; ++i) room->step();
    REQUIRE (room->state()->jobs.size() == 1);
    CHECK (room->state()->jobs[0].id == job);
    CHECK (room->state()->jobs[0].isDone);
    CHECK (room->state()->jobs[0].problem.empty());
    CHECK (std::abs ((double) std::filesystem::file_size (file) / (44100 * 6) - seconds) < 0.1);
}

TEST_CASE ("events can be waited for, and a wait ends when it is no longer wanted")
{
    Room room;
    const auto since = room->state()->lastEvent;
    std::thread later ([&] { std::this_thread::sleep_for (std::chrono::milliseconds (50)); room->say ({}, "darker please"); });
    const auto heard = room->events (since, 10, [] (auto& e) { return e.kind == Kind::said; });
    later.join();
    REQUIRE (! heard.empty());
    CHECK (heard.back().text == "darker please");

    int asked = 0;
    CHECK (room->events (heard.back().number, 60, {}, [&] { return ++asked < 3; }).empty());
    CHECK (asked == 3);
}

TEST_CASE ("requests of several people add up, and an answer closes them")
{
    Room room;
    const int id = room->addRequest ("Undertow");
    CHECK (room->addRequest (" undertow ") == id);
    CHECK (room->state()->requests[0].people == 2);
    REQUIRE (room->answerRequest (id, "in ten minutes"));
    CHECK (room->state()->requests[0].answer == "in ten minutes");
    CHECK (room->addRequest ("undertow") != id);
}

TEST_CASE ("only one agent at a time has the booth, and listeners hear of every change")
{
    Room room;
    int calls = 0;
    const int listener = room->addListener ([&] { ++calls; });
    const auto a = room->connect ("claude", "x", Permission::perform), b = room->connect ("claude", "x", Permission::perform);
    CHECK (room->actor (a).name != room->actor (b).name);
    REQUIRE (room->takeBooth (a));
    CHECK (! room->takeBooth (b));
    room->disconnect (a);
    CHECK (room->takeBooth (b));
    room->step();
    CHECK (calls == 1);
    room->removeListener (listener);
    room->setGoal ("up");
    room->step();
    CHECK (calls == 1);
}
