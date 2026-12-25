#pragma once

#include "base/Result.h"
#include "mcp/protocol/Protocol.h"

namespace spritz::mcp
{
/** Lets programs of the current user, such as spritz-dj-mcp, call the tools over a local socket.

    The network has a thread of its own, on which the handler is called. It must hand on whatever takes
    time, and may reply from any thread. */
class Server
{
public:
    explicit Server (ToolHandler&);
    ~Server();                      // disconnects everyone; no call to the handler follows

    /** Listens at defaultAddress() if no address is given. */
    Status start (std::string address = {});

    static constexpr std::size_t maxClients = 16;
    static constexpr std::size_t maxUnanswered = 32;        // per client; it has to wait to send more

private:
    struct Network;
    std::unique_ptr<Network> network;
};
}
