#pragma once

#include "mcp/protocol/LineReader.h"
#include "mcp/protocol/LocalSocket.h"
#include <array>
#include <deque>

namespace spritz::mcp
{
/** Sends and receives messages over a local socket, one per line.

    Lives until the connection ends or close() is called. Everything happens on the context's thread. */
class MessageStream : public std::enable_shared_from_this<MessageStream>
{
public:
    struct Events
    {
        std::function<void (std::string_view)> onMessage;
        std::function<void()> onTooLong;
        std::function<void()> onClosed;         // once, and never after close()
        std::function<void()> onSent = [] {};   // everything given to send() is on its way
    };

    explicit MessageStream (LocalSocket);

    void start (Events);
    void send (std::string message);
    void close();

    /** While paused nothing more is read, so a client that sends too fast has to wait. */
    void setPaused (bool);

    std::size_t unsentMessages() const          { return unsent.size(); }

private:
    LocalSocket socket;
    Events events;
    LineReader reader;
    std::array<char, 16384> buffer {};
    std::deque<std::string> unsent;
    bool isOpen = false, isPaused = false, isReading = false;

    void read();
    void write();
    void end();
};
}
