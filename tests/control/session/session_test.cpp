#include "Desk.h"
#include "Room.h"
#include "control/SessionHost.h"
#include "control/script/PlanText.h"
#include <catch2/matchers/catch_matchers_string.hpp>
#include <regex>

/** The tools over the session that plays, and not over the stand-in for it. */
using namespace spritz;
using control::SessionHost;
using control::test::Desk;
using session::Permission;
using Catch::Matchers::ContainsSubstring;
using namespace std::chrono_literals;

namespace
{
struct Stage
{
    session::test::Room room;
    SessionHost host { room.session };
    Desk desk { host, [this] (Permission p) { room->setPermission (room->state()->agents.back().connection, p); }, {} };
    std::uint64_t me = desk.join ("claude", Permission::full);

    std::string call (const std::string& tool, mcp::Json arguments = mcp::Json::object(), bool fails = false)
    {
        INFO (tool << " " << arguments.dump());
        const auto r = desk.call (me, tool, std::move (arguments));
        INFO (r.text);
        REQUIRE (r.isError == fails);
        return r.text;
    }

    void addTracks()        { call ("edit", { { "script", "add(t1); add(t2); add(t3)" }, { "label", "three to begin with" } }); }
    std::string item (std::size_t i) const     { return "i" + std::to_string (host.state()->plan->items.at (i).id); }
    std::string mix (std::size_t i) const      { return "x" + std::to_string (host.state()->plan->mixes.at (i).id); }

    /** The answer to a call that ends while music plays. */
    std::string textWhilePlaying (std::future<mcp::ToolResult>& f, double most)
    {
        REQUIRE (room.playUntil ([&] { return f.wait_for (0ms) == std::future_status::ready; }, most));
        const auto r = f.get();
        INFO (r.text);
        REQUIRE_FALSE (r.isError);
        return r.text;
    }
};
}

TEST_CASE_METHOD (Stage, "an agent plans, starts and watches a real set")
{
    addTracks();
    REQUIRE (room->state()->plan->items.size() == 3);
    CHECK (room->state()->history.back().author == "claude");
    CHECK_THAT (call ("plan"), ContainsSubstring (item (2)) && ContainsSubstring (mix (1)));

    // What the plan prints can be sent back to the real plan, too.
    const auto printed = control::mixText (room->state()->plan->mixes[0]);
    call ("edit", { { "script", printed }, { "label", "the same" } });
    CHECK (control::mixText (room->state()->plan->mixes[0]) == printed);

    call ("session", { { "script", "start()" } });
    REQUIRE (room.playUntil ([&] { return room->state()->mode == session::Mode::playing; }, 5));
    room.play (4);
    CHECK_THAT (call ("status"), ContainsSubstring ("playing " + item (0)) && ContainsSubstring ("next " + mix (0)));
    CHECK (room.peak > 0.05f);

    call ("session", { { "script", "stop()" } });
    CHECK (room.playUntil ([&] { return room->state()->mode == session::Mode::idle; }, 30));
}

TEST_CASE_METHOD (Stage, "a wait over the real session ends when the mix begins")
{
    addTracks();
    call ("session", { { "script", "start()" } });
    room.play (1);
    auto f = desk.begin (me, "wait", { { "until", mix (0) }, { "seconds", 290 } });
    CHECK_THAT (textWhilePlaying (f, 280), ContainsSubstring (mix (0)));

    auto request = desk.begin (me, "wait", { { "until", "request" }, { "seconds", 200 } });
    room.play (1);
    CHECK (request.wait_for (0ms) == std::future_status::timeout);
    room->addRequest ("anything by \"Lune\"?");
    CHECK_THAT (textWhilePlaying (request, 20), ContainsSubstring ("Lune"));
}

TEST_CASE_METHOD (Stage, "the real session gives an agent no more than the person did")
{
    addTracks();
    const auto observer = desk.join ("watcher", Permission::observe, "other");
    const auto revision = room->state()->revision;
    CHECK (desk.call (observer, "edit", { { "script", item (0) + ".gain = -2" }, { "label", "quieter" } }).isError);
    CHECK (desk.call (observer, "session", { { "script", "start()" } }).isError);
    CHECK (room->state()->revision == revision);
    CHECK (room->state()->mode == session::Mode::idle);

    const auto suggester = desk.join ("ideas", Permission::suggest, "other");
    const auto proposed = desk.call (suggester, "edit", { { "script", item (0) + ".gain = -2" }, { "label", "quieter" } });
    INFO (proposed.text);
    CHECK_FALSE (proposed.isError);
    CHECK (room->state()->revision == revision);
    REQUIRE (room->state()->proposals.size() == 1);
    CHECK (room->state()->proposals[0].author == "ideas");
}

TEST_CASE_METHOD (Stage, "while a person plays by hand the real session takes proposals only")
{
    addTracks();
    call ("session", { { "script", "start()" } });
    room.play (2);
    room->takeOver();
    room.play (0.2);
    const auto revision = room->state()->revision;
    call ("edit", { { "script", item (2) + ".gain = -2" }, { "label", "quieter" } });
    CHECK (room->state()->revision == revision);
    CHECK (room->state()->proposals.size() == 1);
    CHECK (desk.call (me, "live", { { "script", "loop(" + item (0) + ", len=4)" } }).isError);

    room->giveBack();
    REQUIRE (room.playUntil ([&] { return room->state()->mode == session::Mode::playing; }, 60));
    const auto back = room->state()->revision;          // going on is a change of the plan, too
    call ("edit", { { "script", item (2) + ".gain = -3" }, { "label", "quieter still" } });
    CHECK (room->state()->revision == back + 1);
}

TEST_CASE_METHOD (Stage, "mixes of the real session are heard and suggested")
{
    addTracks();
    const auto heard = desk.call (me, "audition", { { "what", mix (0) } });
    INFO (heard.text);
    REQUIRE_FALSE (heard.isError);
    CHECK_THAT (heard.text, ContainsSubstring (mix (0)) && ContainsSubstring ("score"));

    const auto ideas = desk.call (me, "suggest", { { "from", item (2) }, { "to", "t4" }, { "count", 2 } });
    INFO (ideas.text);
    REQUIRE_FALSE (ideas.isError);
    CHECK_THAT (ideas.text, ContainsSubstring ("t4"));
}

TEST_CASE_METHOD (Stage, "agents never see where files are")
{
    addTracks();
    const auto folder = std::filesystem::path (room.options.libraryFile).parent_path().string();
    for (const auto& [tool, arguments] : std::vector<std::pair<std::string, mcp::Json>> { { "status", mcp::Json::object() }, { "library", { { "q", "Track" } } }, { "track", { { "ref", "t1" } } }, { "plan", { { "what", item (0) } } } })
        CHECK (call (tool, arguments).find (folder) == std::string::npos);

    CHECK_THAT (call ("jobs", { { "script", "import('" + folder + "')" } }, true), ContainsSubstring ("open"));
}
