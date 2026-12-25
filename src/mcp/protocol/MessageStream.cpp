#include "MessageStream.h"

namespace spritz::mcp
{
MessageStream::MessageStream (LocalSocket s) : socket (std::move (s)) {}

void MessageStream::start (Events e)
{
    events = std::move (e);
    reader.onLine = [this] (std::string_view line) { if (isOpen) events.onMessage (line); };
    reader.onTooLong = [this] { if (isOpen) events.onTooLong(); };
    isOpen = true;
    read();
}

void MessageStream::read()
{
    if (isReading || isPaused || ! isOpen) return;
    isReading = true;

    socket.async_read_some (asio::buffer (buffer), [self = shared_from_this()] (asio::error_code error, std::size_t size)
    {
        if (! self->isOpen) return;
        if (error) return self->end();
        self->reader.push ({ self->buffer.data(), size });
        self->isReading = false;        // not before: a message may call setPaused, and reading would overwrite the buffer
        self->read();
    });
}

void MessageStream::setPaused (bool shouldPause)
{
    isPaused = shouldPause;
    read();
}

void MessageStream::send (std::string message)
{
    if (! isOpen) return;
    unsent.push_back (std::move (message) + "\n");
    if (unsent.size() == 1) write();
}

void MessageStream::write()
{
    asio::async_write (socket, asio::buffer (unsent.front()), [self = shared_from_this()] (asio::error_code error, std::size_t)
    {
        if (! self->isOpen) return;
        if (error) return self->end();
        self->unsent.pop_front();
        if (! self->unsent.empty()) self->write();
        else self->events.onSent();
    });
}

void MessageStream::end()
{
    const auto notify = events.onClosed;
    close();
    notify();
}

void MessageStream::close()
{
    isOpen = false;
    asio::error_code ignored;
    socket.close (ignored);
}
}
