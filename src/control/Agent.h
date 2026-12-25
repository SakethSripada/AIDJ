#pragma once

#include "control/Host.h"
#include "mcp/protocol/Protocol.h"
#include <map>

namespace spritz::control
{
/** One connected agent, as long as it is connected. */
struct Agent
{
    session::Actor actor;                       // with the permission it has right now
    std::string client;                         // the program: "claude-ai"
    std::uint64_t lastEvent = 0;                // that it was told about
    std::vector<std::int64_t> edits;            // when, for the limit on how many

    struct Done { std::string script; int base = 0, revision = 0; };
    std::vector<Done> done;                     // its last edits, to recognize one that is sent twice
};

/** Who is connected, and what each may do. Permission belongs to a connection. A person gives it in the
    window, and it is remembered for the key that the bridge keeps, so names alone get nobody in.

    One thread only. */
class Agents
{
public:
    /** The file keeps decisions from one run to the next. Without one they are forgotten. */
    Agents (Host&, std::string file, std::optional<session::Permission> forEveryone = {});

    void joined (std::uint64_t connection, const mcp::Identity&);
    void left (std::uint64_t connection);

    /** With its permission as of now. Null if it has left. */
    Agent* find (std::uint64_t connection);

    /** Remembers what a person has decided since the last call. */
    void learn();

private:
    struct Entry { Agent agent; std::string key; session::Permission known; };

    Host& host;
    std::string file;
    std::optional<session::Permission> forEveryone;
    std::map<std::uint64_t, Entry> entries;             // by the server's number of the connection
    std::map<std::string, session::Permission> decided;

    void save() const;
};

std::string_view nameOf (session::Permission);
std::optional<session::Permission> findPermission (std::string_view);
}
