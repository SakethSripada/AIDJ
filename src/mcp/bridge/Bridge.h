#pragma once

#include "mcp/protocol/MessageStream.h"
#include "mcp/protocol/Protocol.h"

namespace spritz::mcp
{
/** Passes messages between a client and the application.

    While the application isn't running it answers the client itself, so that the client can start
    first, and connects as soon as there is something to connect to, again and again. One thread only. */
class Bridge final : private ToolHandler
{
public:
    /** The name is the one the person gave this agent, or empty for that of the client's program. */
    Bridge (std::string address, std::string name, std::string key, asio::io_context&, Protocol::Send toClient);
    ~Bridge() override;

    void receive (const std::string& message);
    void rejectTooLong()                        { offline.rejectTooLong(); }

    std::size_t unanswered() const              { return pending.size(); }

private:
    std::string address, name, key;
    bool wasLost = false;                           // for the wording of what goes wrong
    asio::io_context& context;
    Protocol::Send toClient;
    Protocol offline;
    std::shared_ptr<MessageStream> application;

    std::string introduction;                       // the client's "initialize", repeated on every new connection
    std::map<std::string, std::string> pending;     // requests sent to the application, by id
    bool isOfflineMuted = false;

    bool connect();
    void lost();
    void receiveFromApplication (std::string_view message);

    void call (ToolCall, Reply) override;
};
}
