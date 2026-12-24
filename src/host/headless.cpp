#include "control/SessionHost.h"
#include "control/Tools.h"
#include "host/Arguments.h"
#include "host/Clock.h"
#include "host/Home.h"
#include "mcp/Server.h"
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <optional>

namespace
{
using namespace aidj;

std::atomic<bool> isOver { false };
static_assert (std::atomic<bool>::is_always_lock_free);

constexpr const char* help = R"(aidj-headless plays a set without a window and without a sound card, and lets agents work on it.

  --home FOLDER         library, cache and models; the application's if it isn't given
  --address ADDRESS     where agents connect, if not where aidj-mcp looks
  --permission LEVEL    what every agent may do: observe, suggest, perform or full. Otherwise what was decided before
  --open FOLDER         agents may import from here and export to here
  --start               begins the set at once, by the plan that is there or by the autopilot
  --resume              goes on by itself if the program was killed during a set
  --record              writes the set to the folder Recordings in the home folder
  --fast                time passes as fast as the computer can
  --seconds N           ends after so much music
)";

int fail (const std::string& message)
{
    std::cerr << "aidj-headless: " << message << '\n';
    return EXIT_FAILURE;
}

std::string textOf (session::LogEntry::Kind kind)
{
    static constexpr const char* names[] = { "mix", "track", "edited", "taken", "given back", "request", "problem", "proposal", "job", "said", "set begins", "set ends", "agent joined", "agent left", "autopilot", "runway" };
    return names[(std::size_t) kind];
}
}

int main (int count, char** given)
{
    const auto arguments = host::readArguments ({ given + 1, (std::size_t) std::max (0, count - 1) }, { "home", "address", "permission", "open", "seconds" }, { "start", "resume", "record", "fast", "help" });
    if (! arguments) return fail (arguments.error().message);
    if (arguments->has ("help")) { std::cout << help; return EXIT_SUCCESS; }
    if (! arguments->words.empty()) return fail ("what is '" + arguments->words.front() + "'? See --help");

    const auto seconds = arguments->number ("seconds", 0);
    if (! seconds) return fail (seconds.error().message);
    const auto permission = arguments->has ("permission") ? control::findPermission (arguments->text ("permission")) : std::nullopt;
    if (arguments->has ("permission") && ! permission) return fail ("--permission is observe, suggest, perform or full");
    const auto home = host::homeFolder (arguments->text ("home"));
    if (! home) return fail (home.error().message);

    const bool isFast = arguments->has ("fast");
    auto options = host::optionsFor (*home, given[0]);
    options.startsThreads = ! isFast;

    // In fast time the hours of the set have to pass for everyone in it.
    std::atomic<host::Clock*> clock { nullptr };
    const auto began = std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::system_clock::now().time_since_epoch()).count();
    if (isFast) options.clock = [&] { const auto* c = clock.load(); return began + (c != nullptr ? c->milliseconds() : 0); };

    const auto created = session::Session::create (options);
    if (! created) return fail (created.error().message);
    const auto& session = *created;
    host::Clock running (*session);
    clock = &running;

    std::uint64_t told = session->state()->lastEvent;
    const int listener = session->addListener ([&]
    {
        for (auto& e : session->events (told))
        {
            std::cout << textOf (e.kind) << (e.who.empty() ? "" : " by " + e.who) << (e.text.empty() ? "" : ": " + e.text) << std::endl;
            told = e.number;
        }
        if (permission)
            for (auto& a : session->state()->agents) if (a.permission != *permission) session->setPermission (a.connection, *permission);
    });

    if (arguments->has ("open")) session->openFolder (arguments->text ("open"));
    control::SessionHost view (session);
    control::Tools tools (view, host::join (*home, "agents.json"));
    std::optional<mcp::Server> server (tools);
    if (const auto started = server->start (arguments->text ("address")); ! started) return fail (started.error().message);
    std::cout << "listening" << std::endl;

    std::signal (SIGINT, [] (int) { isOver = true; });
    std::signal (SIGTERM, [] (int) { isOver = true; });

    const session::Actor person;
    if (arguments->has ("record")) if (const auto done = session->record (true, person); ! done) return fail (done.error().message);
    const bool wasInterrupted = session->state()->mode == session::Mode::paused;
    if (wasInterrupted && arguments->has ("resume")) { if (const auto done = session->pause (false, person); ! done) return fail (done.error().message); }
    else if (! wasInterrupted && arguments->has ("start")) { if (const auto done = session->start (person); ! done) return fail (done.error().message); }

    running.run (isOver, isFast, *seconds);

    server.reset();
    if (session->audio().isRecording()) (void) session->record (false, person);
    if (session->state()->mode != session::Mode::idle) (void) session->stop (person);
    session->removeListener (listener);
    return EXIT_SUCCESS;
}
