#pragma once

#include "control/Agent.h"
#include "control/Waits.h"
#include <condition_variable>
#include <deque>
#include <thread>

namespace spritz::control
{
/** The tools behind the MCP server.

    Most calls are answered one after the other on a thread of their own, in the order they came. Two more
    threads listen to mixes for audition and suggest. Calls of wait stay in a list until something happens. */
class Tools final : public mcp::ToolHandler
{
public:
    /** `decisions` is the file that remembers which agent may do what; empty to forget it at the end.
        With `forEveryone` nobody has to ask, because nobody may be there to answer. */
    Tools (Host&, std::string decisions, std::optional<session::Permission> forEveryone = {});

    /** Calls that are still open get no reply, so the server goes first. */
    ~Tools() override;

    void call (mcp::ToolCall, Reply) override;
    void joined (std::uint64_t connection, const mcp::Identity&) override;
    void left (std::uint64_t connection) override;

    static constexpr int editsPerMinute = 30;

private:
    using Task = std::function<void()>;

    struct Waiting
    {
        mcp::ToolCall call;
        Reply reply;
        WaitFor until;
        std::uint64_t since = 0;
        std::int64_t from = 0, end = 0, nextSign = 0;       // Unix milliseconds
    };

    Host& host;
    Agents agents;                              // quick thread only, like the list of those that wait
    std::vector<Waiting> waits;

    std::mutex mutex;
    std::condition_variable hasQuick, hasSlow;
    std::deque<Task> quick, slow;
    bool isStopping = false, hasChanged = false;
    std::atomic<bool> stopsSlow { false };
    std::vector<std::thread> threads;
    std::function<void()> stopListening;

    void post (Task, bool isSlow = false);
    void runQuick();
    void runSlow();

    void answer (mcp::ToolCall, const Reply&);
    void answerSlowly (mcp::ToolCall, Reply, session::Actor, std::string client);
    void beginWait (mcp::ToolCall, const Reply&, Agent&);
    void lookAtWaits();
    bool finishWait (Waiting&);
    void noteWaiting (const Waiting&, bool isWaiting);

    mcp::ToolResult finish (const Result<struct Answer>&) const;
};
}
