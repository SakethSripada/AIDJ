#pragma once

#include "mcp/protocol/Json.h"
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace spritz::mcp
{
struct ToolResult
{
    std::string text;
    bool isError = false;
    std::vector<std::string> pictures {};       // PNG files, shown after the text
};

/** Who is at the other end. All of it comes from the client, so it proves nothing by itself. */
struct Identity
{
    std::string name = "agent";                 // made safe to show; never one that the person or the autopilot has
    std::string client = "agent";               // the program, as "claude-code"
    std::string key;                            // known only to this configuration of the bridge, or empty

    bool operator== (const Identity&) const = default;
};

/** Short and plain, for anything that may show it. Names of the person and the autopilot become "agent". */
std::string safeName (std::string_view);

struct ToolCall
{
    std::string tool;                           // one of toolDefinitions(), with arguments that fit its schema
    Json arguments;
    Identity by;
    std::uint64_t connection = 0;               // set by the server

    /** Tells the client how far it is, if it wants to know. Any part of `total`, growing. */
    std::function<void (double done, double total, std::string message)> progress = [] (double, double, std::string) {};

    /** Set when nobody wants the answer any more. A call that hasn't begun shouldn't. */
    std::shared_ptr<std::atomic<bool>> isCanceled = std::make_shared<std::atomic<bool>> (false);
};

class ToolHandler
{
public:
    using Reply = std::function<void (ToolResult)>;

    virtual ~ToolHandler() = default;

    /** Replies once, now or later. Under a Server this must not block, and may reply from any thread;
        under a Protocol by itself, only from the thread that called. */
    virtual void call (ToolCall, Reply) = 0;

    /** A server's client has said who it is, or has gone. */
    virtual void joined (std::uint64_t /*connection*/, const Identity&) {}
    virtual void left (std::uint64_t /*connection*/) {}
};

/** One client's side of the Model Context Protocol, whatever carries the messages.

    Speaks 2026-07-28, where every request describes itself, and 2025-11-25 and 2025-06-18, where
    the client introduces itself with "initialize". Use it on one thread only. */
class Protocol
{
public:
    using Send = std::function<void (std::string message)>;

    Protocol (ToolHandler&, Send);
    ~Protocol();                                // cancels the calls that are still running
    Protocol (const Protocol&) = delete;
    Protocol& operator= (const Protocol&) = delete;

    /** Handles one message: a JSON object, without a line end. */
    void receive (std::string_view message);

    /** Answers a message that was too long to read. */
    void rejectTooLong();

    std::size_t callsInProgress() const         { return calls.size(); }

    /** Set by the bridge, for the person's name of this agent instead of the program's. */
    void setName (std::string_view name, std::string key);

    const Identity& identity() const            { return who; }
    /** Whether the client has said which program it is. */
    bool isIntroduced() const                   { return hasClient; }

private:
    struct Request;

    ToolHandler& tools;
    Send send;
    bool isInitialized = false, hasClient = false, hasOwnName = false;
    Identity who;

    // Replies that arrive after the client has gone find this empty.
    std::shared_ptr<Protocol*> self = std::make_shared<Protocol*> (this);

    struct Running { std::shared_ptr<std::atomic<bool>> isCanceled; Json progressToken; double progress = -1; };
    std::map<std::string, Running> calls;       // by request id, as JSON

    void handle (const Request&);
    void initialize (const Request&);
    void introduce (const Json& clientInfo);
    void callTool (const Request&);
    void reportProgress (const std::string& call, double done, double total, std::string message);
    void cancel (const Json& params);
    void respond (const Request&, Json result);
    void fail (const Json* id, int code, const std::string& message, Json data = {});
};
}
