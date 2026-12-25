#include "Room.h"

using namespace spritz;
using namespace spritz::session;
using namespace spritz::session::test;

namespace
{
Actor agent (const std::string& name, Permission p = Permission::perform)   { return { name, p, false, 1 }; }
}

TEST_CASE ("an edit makes a revision, and undo and redo lead back to the same plans")
{
    Room room;
    const auto first = room.edit ("add(t1); add(t2); add(t3)");
    CHECK (first.revision == 1);
    REQUIRE (room->state()->plan->items.size() == 3);
    CHECK (room->state()->plan->mixes.size() == 2);
    const auto three = *room->state()->plan;

    room.edit ("i" + std::to_string (three.items[1].id) + ".gain = -2");
    const auto quieter = *room->state()->plan;
    CHECK (! areSame (three, quieter));

    REQUIRE (room->undo ({}));
    CHECK (areSame (*room->state()->plan, three));
    CHECK (room->state()->history.back().undoes == 2);
    REQUIRE (room->redo ({}));
    CHECK (areSame (*room->state()->plan, quieter));
    REQUIRE (room->undo ({}));
    REQUIRE (room->undo ({}));
    CHECK (room->state()->plan->items.empty());
    CHECK (! room->undo ({}));
    REQUIRE (room->redo ({}));
    CHECK (areSame (*room->state()->plan, three));
}

TEST_CASE ("a change isn't taken back from under a later one, even if the value has come back since")
{
    Room room;
    room.edit ("add(t1); add(t2)");
    const auto start = *room->state()->plan;
    const Actor claude { "claude", Permission::perform, false, 1 }, gemini { "gemini", Permission::perform, false, 2 };
    const auto item = room->state()->plan->items.back().id;
    const auto gain = [&] (const Actor& by, int value)
    {
        EditRequest r;
        r.by = by;
        r.label = "gain";
        r.script = "i" + std::to_string (item) + ".gain = " + std::to_string (value);
        REQUIRE (room->edit (r));
    };

    gain (claude, -1);
    gain (gemini, -2);
    gain (gemini, -1);
    const auto refused = room->undo (claude);
    REQUIRE_FALSE (refused);
    CHECK (refused.error().message.find ("gemini in r4") != std::string::npos);
    for (int i = 0; i < 3; ++i) CHECK (room->undo ({}));
    CHECK (areSame (*room->state()->plan, start));
}

TEST_CASE ("undo takes back one's own change and keeps those of others")
{
    Room room;
    room.edit ("add(t1); add(t2); add(t3)");
    const auto items = room->state()->plan->items;
    const auto ref = [&] (int i) { return "i" + std::to_string (items[(std::size_t) i].id); };

    room.edit (ref (0) + ".gain = -1", agent ("claude"));
    room.edit (ref (1) + ".gain = -3", agent ("gemini"));
    REQUIRE (room->undo (agent ("claude")));
    CHECK (room->state()->plan->items[0].gainDb == 0);
    CHECK (room->state()->plan->items[1].gainDb == -3);

    // An agent can't undo what isn't its own.
    CHECK (! room->undo (agent ("claude")));

    // What has been changed again since can't just be taken back.
    room.edit (ref (2) + ".gain = -1", agent ("claude"));
    room.edit (ref (2) + ".gain = -4", agent ("gemini"));
    const auto failed = room->undo (agent ("claude"));
    REQUIRE (! failed);
    CHECK (failed.error().message.find ("gemini") != std::string::npos);
}

TEST_CASE ("two who change the same thing find out, and different things don't collide")
{
    Room room;
    room.edit ("add(t1); add(t2); add(t3)");
    const auto items = room->state()->plan->items;
    const auto ref = [&] (int i) { return "i" + std::to_string (items[(std::size_t) i].id); };
    const int base = room->state()->revision;

    room.edit (ref (0) + ".gain = -1", agent ("gemini"));

    EditRequest r;
    r.by = agent ("claude");
    r.base = base;
    r.script = ref (0) + ".gain = -2";
    CHECK (room.failedEdit (r).find ("gemini") != std::string::npos);
    r.script = ref (1) + ".gain = -2";
    CHECK (room.failedEdit (r).empty());
    r.base = 99;
    CHECK (! room.failedEdit (r).empty());
}

TEST_CASE ("permissions hold for edits, proposals and acceptance")
{
    Room room;
    EditRequest r;
    r.script = "add(t1)";
    r.by = agent ("claude", Permission::suggest);
    CHECK (! room.failedEdit (r).empty());
    r.how = EditRequest::How::propose;
    const auto proposed = room->edit (r);
    REQUIRE (proposed);
    CHECK (room->state()->revision == 0);
    REQUIRE (room->state()->proposals.size() == 1);
    CHECK (room->state()->proposals[0].result->items.size() == 1);

    CHECK (! room->accept (proposed->proposal, agent ("claude", Permission::suggest)));
    REQUIRE (room->accept (proposed->proposal, {}));
    CHECK (room->state()->proposals.empty());
    REQUIRE (room->state()->plan->items.size() == 1);
    CHECK (room->state()->plan->items[0].author == "claude");

    r.by = agent ("claude", Permission::observe);
    CHECK (! room.failedEdit (r).empty());
    r.how = EditRequest::How::check;
    CHECK (room.failedEdit (r).empty());
}

TEST_CASE ("a proposal is shown on the latest plan, and goes when it no longer fits")
{
    Room room;
    room.edit ("add(t1); add(t2)");
    const auto id = std::to_string (room->state()->plan->items[1].id);

    EditRequest r;
    r.script = "i" + id + ".gain = -2";
    r.by = agent ("claude", Permission::suggest);
    r.how = EditRequest::How::propose;
    REQUIRE (room->edit (r));

    room.edit ("add(t3)");
    REQUIRE (room->state()->proposals.size() == 1);
    CHECK (room->state()->proposals[0].result->items.size() == 3);
    room.edit ("remove(i" + id + ")");
    CHECK (room->state()->proposals.empty());
}
