#include "Tools.h"
#include "control/tools/Tool.h"
#include "dsp/core/Numbers.h"
#include <algorithm>
#include <chrono>

namespace spritz::control
{
using namespace std::chrono_literals;

namespace
{
using Function = ToolReply (*) (const Call&);

const std::map<std::string, Function, std::less<>>& functions()
{
    static const std::map<std::string, Function, std::less<>> all {
        { "status", statusTool }, { "library", libraryTool }, { "track", trackTool }, { "plan", planTool }, { "suggest", suggestTool },
        { "audition", auditionTool }, { "review", reviewTool }, { "live", liveTool }, { "requests", requestsTool },
        { "session", sessionTool }, { "jobs", jobsTool }, { "help", helpTool } };
    return all;
}

bool isSlow (const std::string& tool)       { return tool == "audition" || tool == "suggest"; }

/** For the list of agents in the window: "edit: Bass swap earlier". */
std::string activity (const mcp::ToolCall& c)
{
    for (const auto* name : { "label", "what", "ref", "q", "script", "topic" })
        if (const auto found = c.arguments.find (name); found != c.arguments.end() && found->is_string() && ! found->get<std::string>().empty())
            return c.tool + ": " + oneLine (found->get<std::string>(), 60);
    return c.tool;
}

/** A tool that throws has a bug, which is no reason to stop the music. */
template <class Work>
ToolReply guarded (Work work)
{
    try                                     { return work(); }
    catch (const std::exception& e)         { return Error { "something went wrong inside Spritz DJ: " + oneLine (e.what(), 200) }; }
}
}

Tools::Tools (Host& h, std::string decisions, std::optional<session::Permission> forEveryone)
    : host (h), agents (h, std::move (decisions), forEveryone)
{
    threads.emplace_back ([this] { runQuick(); });
    for (int i = 0; i < 2; ++i) threads.emplace_back ([this] { runSlow(); });

    stopListening = host.listen ([this]
    {
        { const std::lock_guard lock (mutex); hasChanged = true; }
        hasQuick.notify_one();
    });
}

Tools::~Tools()
{
    stopListening();
    stopsSlow = true;
    { const std::lock_guard lock (mutex); isStopping = true; }
    hasQuick.notify_all();
    hasSlow.notify_all();
    for (auto& t : threads) t.join();
}

void Tools::post (Task task, bool toSlow)
{
    { const std::lock_guard lock (mutex); (toSlow ? slow : quick).push_back (std::move (task)); }
    (toSlow ? hasSlow : hasQuick).notify_one();
}

void Tools::joined (std::uint64_t connection, const mcp::Identity& who)    { post ([this, connection, who] { agents.joined (connection, who); }); }

void Tools::left (std::uint64_t connection)
{
    post ([this, connection]
    {
        std::erase_if (waits, [connection] (auto& w) { return w.call.connection == connection; });
        agents.left (connection);
    });
}

void Tools::call (mcp::ToolCall c, Reply reply)
{
    post ([this, c = std::move (c), reply = std::move (reply)] { answer (c, reply); });
}

void Tools::runQuick()
{
    for (;;)
    {
        Task task;
        {
            std::unique_lock lock (mutex);
            const auto isWanted = [this] { return isStopping || ! quick.empty() || (hasChanged && ! waits.empty()); };

            // The position in the set and the clock change without telling anybody.
            if (waits.empty()) hasQuick.wait (lock, isWanted);
            else               hasQuick.wait_for (lock, 200ms, isWanted);

            if (isStopping) return;
            hasChanged = false;
            if (! quick.empty()) { task = std::move (quick.front()); quick.pop_front(); }
        }

        if (task) task();
        lookAtWaits();
    }
}

void Tools::runSlow()
{
    for (;;)
    {
        Task task;
        {
            std::unique_lock lock (mutex);
            hasSlow.wait (lock, [this] { return isStopping || ! slow.empty(); });
            if (isStopping) return;
            task = std::move (slow.front());
            slow.pop_front();
        }
        task();
    }
}

mcp::ToolResult Tools::finish (const ToolReply& r) const
{
    // The state after the call, so that its revision and fence are the ones to go on from.
    const auto first = header (host, *host.state()) + "\n";
    if (! r) return { first + "error: " + r.error().message, true };
    return { first + r->text, false, r->pictures };
}

void Tools::answer (mcp::ToolCall c, const Reply& reply)
{
    if (*c.isCanceled) return;
    auto* agent = agents.find (c.connection);
    if (agent == nullptr) return;                   // left while the call was in the queue

    if (c.tool == "wait")
    {
        beginWait (std::move (c), reply, *agent);
        return;
    }

    host.noteActivity (agent->actor.connection, activity (c), false);
    if (isSlow (c.tool)) { answerSlowly (std::move (c), reply, agent->actor, agent->client); return; }

    if (c.tool == "edit" || c.tool == "live")
    {
        const auto now = host.now();
        std::erase_if (agent->edits, [now] (auto at) { return at < now - 60000; });
        if ((int) agent->edits.size() >= editsPerMinute)
        {
            reply (finish (Error { "that is more than " + std::to_string (editsPerMinute) + " edits a minute. Put related changes into one script" }));
            return;
        }
        agent->edits.push_back (now);
    }

    const Call call { host, c.arguments, host.state(), agent->actor, agent->client };
    reply (finish (guarded ([&]() -> ToolReply
    {
        if (c.tool == "edit") return editTool (call, agent->done);
        const auto found = functions().find (c.tool);
        if (found == functions().end()) return Error { "there is no tool " + foreign (c.tool, 40) };
        return found->second (call);
    })));
}

void Tools::answerSlowly (mcp::ToolCall c, Reply reply, session::Actor by, std::string client)
{
    post ([this, c = std::move (c), reply = std::move (reply), by = std::move (by), client = std::move (client)]
    {
        if (*c.isCanceled) return;
        Call call { host, c.arguments, host.state(), by, client };
        auto told = std::chrono::steady_clock::now();
        const auto start = told;

        call.keepGoing = [&] (double part)
        {
            if (const auto now = std::chrono::steady_clock::now(); now - told > 500ms)
            {
                told = now;
                c.progress (part, 1, "listening, " + std::to_string ((int) (100 * std::clamp (part, 0.0, 1.0))) + " %");
            }
            return ! *c.isCanceled && ! stopsSlow;
        };

        auto result = guarded ([&] { return functions().at (c.tool) (call); });
        if (*c.isCanceled || stopsSlow) return;

        const std::chrono::duration<double> took = std::chrono::steady_clock::now() - start;
        if (result) result->text += "\ntook " + dsp::printNumber (took.count(), 1) + " s";
        reply (finish (result));
    }, true);
}

//==============================================================================
void Tools::beginWait (mcp::ToolCall c, const Reply& reply, Agent& agent)
{
    const auto state = host.state();
    auto text = c.arguments.value ("until", std::string());
    if (dsp::trimmed (text).empty()) text = "runway<300, human, request, problem";
    const auto until = WaitFor::parse (text, *state, host.tracks());
    if (! until) { reply (finish (until.error())); return; }

    const auto limit = longestWait (agent.client);
    auto seconds = limit.value_or (50);
    if (const auto wanted = c.arguments.find ("seconds"); wanted != c.arguments.end())
        seconds = limit ? std::min (*limit, (int) wanted->get<double>()) : (int) wanted->get<double>();

    const auto given = c.arguments.find ("since");
    const auto since = given != c.arguments.end() ? (std::uint64_t) given->get<double>() : agent.lastEvent;
    const auto now = host.now();
    Waiting w { std::move (c), reply, *until, since, now, now + seconds * 1000LL, now + 25000 };

    noteWaiting (w, true);
    if (! finishWait (w)) waits.push_back (std::move (w));
}

void Tools::noteWaiting (const Waiting& w, bool isWaiting)
{
    if (const auto* agent = agents.find (w.call.connection)) host.noteActivity (agent->actor.connection, isWaiting ? "waits" : "", isWaiting);
}

void Tools::lookAtWaits()
{
    std::erase_if (waits, [this] (auto& w)
    {
        if (! *w.call.isCanceled) return finishWait (w);
        noteWaiting (w, false);
        return true;
    });
}

bool Tools::finishWait (Waiting& w)
{
    auto* agent = agents.find (w.call.connection);
    if (agent == nullptr) return true;

    const auto state = host.state();
    const auto now = host.now();
    auto events = host.eventsSince (w.since);
    std::erase_if (events, [&] (auto& e) { return e.who == agent->actor.name; });       // it knows what it did

    const bool isWoken = std::any_of (events.begin(), events.end(), [&] (auto& e) { return w.until.wakes (e); });
    const auto reason = w.until.holds (host, *state);
    const auto waited = std::to_string ((now - w.from) / 1000) + " s";

    if (! isWoken && reason.empty() && now < w.end)
    {
        if (now >= w.nextSign)
        {
            // Some programs give up on a call that shows no sign of life.
            w.call.progress ((double) (now - w.from) / 1000, (double) (w.end - w.from) / 1000, "waiting, runway " + durationText (host.runwaySeconds()));
            w.nextSign = now + 25000;
        }
        return false;
    }

    std::string text = "last event e" + std::to_string (state->lastEvent) + ", after " + waited;
    if (! reason.empty()) text += "\n" + reason;
    if (events.size() > 25) text += "\n" + std::to_string (events.size() - 25) + " earlier events, see status(show='log')";
    for (std::size_t i = events.size() > 25 ? events.size() - 25 : 0; i < events.size(); ++i) text += "\n" + eventText (events[i]);
    if (! isWoken && reason.empty()) text += "\nnothing that needs you. Wait again";

    agent->lastEvent = std::max (state->lastEvent, w.since);
    noteWaiting (w, false);
    w.reply (finish (Answer { text }));
    return true;
}
}
