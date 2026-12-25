#include "SessionImpl.h"
#include "control/script/Values.h"
#include "dsp/core/Numbers.h"
#include <algorithm>

/** Who is connected, what they may do, and what the room asks for. */
namespace spritz::session
{
using control::refOf;

AgentInfo* Session::Impl::agent (std::uint64_t connection)
{
    const auto found = std::find_if (now.agents.begin(), now.agents.end(), [connection] (auto& a) { return a.connection == connection; });
    return found == now.agents.end() ? nullptr : &*found;
}

Actor Session::Impl::actor (std::uint64_t connection) const
{
    const auto s = state();
    for (auto& a : s->agents)
        if (a.connection == connection)
            // While a person plays, agents may only put something forward.
            return { a.name, s->mode == Mode::handsOn ? std::min (a.permission, Permission::suggest) : a.permission, false, connection };
    return { "somebody who has left", Permission::observe, false, connection };
}

//==============================================================================
std::uint64_t Session::connect (std::string name, std::string client, Permission p)
{
    const Impl::Change change (*impl);
    name = std::string (dsp::trimmed (name));
    if (name.empty()) name = "agent";
    // These two mean something else.
    if (name == "you" || name == "autopilot") name += " (agent)";

    const auto isTaken = [&] (const std::string& n) { return std::any_of (impl->now.agents.begin(), impl->now.agents.end(), [&] (auto& a) { return a.name == n; }); };
    const auto wanted = name;
    for (int i = 2; isTaken (name); ++i) name = wanted + " " + std::to_string (i);

    AgentInfo a;
    a.connection = ++impl->lastConnection;
    a.name = name;
    a.client = std::move (client);
    a.permission = p;
    a.lastSeenAt = impl->clock();
    impl->now.agents.push_back (a);
    impl->log (LogEntry::Kind::agentJoined, name, a.client);
    return a.connection;
}

void Session::disconnect (std::uint64_t connection)
{
    const Impl::Change change (*impl);
    const auto* a = impl->agent (connection);
    if (a == nullptr) return;
    const auto name = a->name;
    std::erase_if (impl->now.agents, [connection] (auto& x) { return x.connection == connection; });
    impl->log (LogEntry::Kind::agentLeft, name, "");
}

void Session::setPermission (std::uint64_t connection, Permission p)
{
    const Impl::Change change (*impl);
    auto* a = impl->agent (connection);
    if (a == nullptr || a->permission == p) return;
    a->permission = p;
    if (p < Permission::perform) a->hasBooth = false;
    impl->touch();
}

void Session::noteActivity (std::uint64_t connection, std::string doing, bool isWaiting)
{
    const Impl::Change change (*impl);
    auto* a = impl->agent (connection);
    if (a == nullptr) return;
    a->lastSeenAt = impl->clock();
    if (! doing.empty()) a->doing = std::move (doing);
    a->isWaiting = isWaiting;
    impl->touch();
}

Actor Session::actor (std::uint64_t connection) const       { return impl->actor (connection); }

Status Session::takeBooth (std::uint64_t connection)
{
    const Impl::Change change (*impl);
    auto* a = impl->agent (connection);
    if (a == nullptr) return Error { "you aren't connected any more" };
    if (const auto allowed = mustBe (impl->actor (connection), Permission::perform, "play live"); ! allowed) return allowed;
    for (auto& other : impl->now.agents)
        if (other.hasBooth && other.connection != connection) return Error { other.name + " has the booth; only one agent can play live at a time" };
    if (! a->hasBooth) impl->touch();
    a->hasBooth = true;
    return Ok {};
}

Status Session::leaveBooth (std::uint64_t connection)
{
    const Impl::Change change (*impl);
    auto* a = impl->agent (connection);
    if (a == nullptr || ! a->hasBooth) return Error { "you don't have the booth" };
    a->hasBooth = false;
    impl->touch();
    return Ok {};
}

//==============================================================================
void Session::say (const Actor& by, std::string text)
{
    const Impl::Change change (*impl);
    auto& said = impl->now.sayings;
    said.push_back ({ 0, impl->clock(), LogEntry::Kind::said, by.name, text });
    if (said.size() > 20) said.erase (said.begin());
    impl->log (LogEntry::Kind::said, by.name, std::move (text));
    impl->touch();
}

int Session::addRequest (std::string text)
{
    const Impl::Change change (*impl);
    text = std::string (dsp::trimmed (text));
    if (text.empty()) return 0;
    auto& all = impl->now.requests;

    // The same wish again makes it stronger, not longer.
    for (auto& r : all)
        if (r.answer.empty() && dsp::lowerCase (r.text) == dsp::lowerCase (text))
        {
            ++r.people;
            impl->touch();
            impl->journal.note (impl->now, impl->setName);
            return r.id;
        }

    Request r;
    r.id = all.empty() ? 1 : all.back().id + 1;
    r.text = std::move (text);
    r.at = impl->clock();
    all.push_back (r);
    constexpr std::size_t most = 200;
    if (all.size() > most) all.erase (all.begin());
    impl->log (LogEntry::Kind::request, "you", refOf ('q', r.id) + " " + r.text);
    impl->journal.note (impl->now, impl->setName);
    return r.id;
}

Status Session::answerRequest (int id, std::string answer)
{
    const Impl::Change change (*impl);
    for (auto& r : impl->now.requests)
        if (r.id == id)
        {
            r.answer = answer.empty() ? "done" : std::move (answer);
            impl->touch();
            impl->journal.note (impl->now, impl->setName);
            return Ok {};
        }
    return Error { "there is no request q" + std::to_string (id) };
}
}
