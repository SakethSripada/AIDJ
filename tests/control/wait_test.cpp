#include "Desk.h"
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

using namespace spritz::control;
using namespace spritz::control::test;
using spritz::session::LogEntry;
using spritz::session::Permission;
using Catch::Matchers::ContainsSubstring;
using namespace std::chrono_literals;

namespace
{
struct Waiter
{
    FakeHost host;
    Desk desk { host };
    std::uint64_t me = desk.join ("claude", Permission::perform);

    std::future<spritz::mcp::ToolResult> wait (const std::string& until, int seconds = 200)
    {
        auto f = desk.begin (me, "wait", { { "until", until }, { "seconds", seconds } });
        waitUntilItWaits();
        CHECK (f.wait_for (60ms) == std::future_status::timeout);
        return f;
    }

    /** Otherwise the clock of the host may move on before the wait has begun. */
    void waitUntilItWaits()
    {
        for (int i = 0; i < 1000 && ! host.state()->agents.back().isWaiting; ++i) std::this_thread::sleep_for (5ms);
        REQUIRE (host.state()->agents.back().isWaiting);
    }

    static std::string textOf (std::future<spritz::mcp::ToolResult>& f)
    {
        REQUIRE (f.wait_for (5s) == std::future_status::ready);
        const auto r = f.get();
        INFO (r.text);
        REQUIRE_FALSE (r.isError);
        return r.text;
    }
};
}

TEST_CASE_METHOD (Waiter, "a wait ends with what it waited for, and only then")
{
    auto f = wait ("request");
    host.log (LogEntry::Kind::problem, "", "the disk is slow");
    CHECK (f.wait_for (60ms) == std::future_status::timeout);
    host.log (LogEntry::Kind::request, "", "anything by Lune?");
    const auto text = textOf (f);
    CHECK_THAT (text, ContainsSubstring ("request: \"anything by Lune?\"") && ContainsSubstring ("problem: \"the disk is slow\""));

    // It has been told, so the next wait begins after it.
    auto next = wait ("request");
    host.log (LogEntry::Kind::request, "", "polka");
    CHECK_THAT (textOf (next), ContainsSubstring ("polka") && ! ContainsSubstring ("Lune"));
}

TEST_CASE_METHOD (Waiter, "what has already happened is told at once")
{
    host.log (LogEntry::Kind::taken, "you", "i7.low");
    auto f = desk.begin (me, "wait", { { "until", "human" } });
    CHECK_THAT (textOf (f), ContainsSubstring ("taken by you: i7.low"));

    const auto first = host.state()->lastEvent;
    host.log (LogEntry::Kind::givenBack, "you", "i7.low");
    f = desk.begin (me, "wait", { { "until", "human" }, { "since", first } });
    CHECK_THAT (textOf (f), ContainsSubstring ("given back") && ! ContainsSubstring ("e" + std::to_string (first) + " "));
}

TEST_CASE_METHOD (Waiter, "places, runway and time end a wait")
{
    auto f = wait ("i7:33");
    host.advance (62);
    CHECK_THAT (textOf (f), ContainsSubstring ("i7:33 is reached"));

    f = wait ("runway<300");
    host.advance (host.runwaySeconds() - 200);
    CHECK_THAT (textOf (f), ContainsSubstring ("runway is under 5:00"));

    f = wait ("request", 30);
    host.advance (31);
    CHECK_THAT (textOf (f), ContainsSubstring ("nothing that needs you"));

    f = wait ("mix");
    host.editAsPerson ("add(t812)");
    CHECK (f.wait_for (60ms) == std::future_status::timeout);
}

TEST_CASE_METHOD (Waiter, "one's own doings are no news")
{
    auto f = wait ("proposal, human");
    desk.call (me, "edit", { { "script", "i9.gain = -2" }, { "label", "Idea" }, { "mode", "propose" } });
    CHECK (f.wait_for (60ms) == std::future_status::timeout);
    host.editAsPerson ("i9.gain = -3");
    CHECK_THAT (textOf (f), ContainsSubstring ("edited by you"));
}

TEST_CASE_METHOD (Waiter, "a wait is no longer than the program can stand")
{
    auto f = wait ("request", 3000);            // claude-ai gives up after four minutes
    host.advance (231);
    CHECK_THAT (textOf (f), ContainsSubstring ("after 231 s"));

    const auto other = desk.join ("mine", Permission::observe, "my-program");
    f = desk.begin (other, "wait", { { "until", "request" }, { "seconds", 600 } });
    waitUntilItWaits();
    host.advance (400);
    CHECK (f.wait_for (300ms) == std::future_status::timeout);
    host.advance (201);
    textOf (f);
}

TEST_CASE_METHOD (Waiter, "a wait that nobody needs any more goes away, and others go on")
{
    spritz::mcp::ToolCall copy;
    auto canceled = desk.begin (me, "wait", { { "until", "request" } }, &copy);
    const auto isWaiting = [&] { return host.state()->agents.at (0).isWaiting; };
    for (int i = 0; i < 200 && ! isWaiting(); ++i) std::this_thread::sleep_for (5ms);
    CHECK (isWaiting());
    *copy.isCanceled = true;
    for (int i = 0; i < 200 && isWaiting(); ++i) std::this_thread::sleep_for (5ms);
    CHECK_FALSE (isWaiting());

    desk.call (me, "status");                   // works while another one waits
    CHECK (desk.call (me, "wait", { { "until", "sunrise" } }).isError);
    CHECK (desk.call (me, "wait", { { "until", "i99:3" } }).isError);

    auto left = desk.begin (me, "wait", { { "until", "request" } });
    desk.leave (me);
    for (int i = 0; i < 200 && ! host.state()->agents.empty(); ++i) std::this_thread::sleep_for (5ms);
    CHECK (host.state()->agents.empty());
}

TEST_CASE_METHOD (Waiter, "long auditions report their progress and can be stopped, while other tools answer")
{
    host.auditionSeconds = 1.5;
    std::atomic<int> reports { 0 };
    std::atomic<double> last { 0 };
    auto f = desk.begin (me, "audition", { { "what", "x7" }, { "picture", false } }, nullptr, [&] (double done, double, const std::string&) { ++reports; last = done; });
    CHECK_FALSE (desk.call (me, "status").isError);
    CHECK (f.wait_for (0ms) == std::future_status::timeout);
    textOf (f);
    CHECK (reports >= 1);
    CHECK (last > 0);

    host.auditionSeconds = 60;
    spritz::mcp::ToolCall copy;
    auto stopped = desk.begin (me, "audition", { { "what", "x7" } }, &copy);
    for (int i = 0; i < 400 && host.auditions < 2; ++i) std::this_thread::sleep_for (5ms);
    *copy.isCanceled = true;
    host.auditionSeconds = 0;
    f = desk.begin (me, "audition", { { "what", "x7" } });
    textOf (f);
}
