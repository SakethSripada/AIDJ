#pragma once

#include "base/Result.h"
#include "mcp/protocol/Address.h"
#include <asio.hpp>
#include <functional>
#include <memory>

/** A connection between two programs of the same user on this computer: a Unix domain socket, or a
    named pipe on Windows. Nobody else on the computer can open it. */
namespace spritz::mcp
{
#ifdef _WIN32
using LocalSocket = asio::windows::stream_handle;
#else
using LocalSocket = asio::local::stream_protocol::socket;
#endif

/** Fails if nothing listens there, or if what does belongs to another user. */
Result<LocalSocket> connectTo (const std::string& address, asio::io_context&);

/** Listens until it is destroyed. */
class LocalListener
{
public:
    /** Calls the function on the context's thread for each client. Fails if another program is
        listening at the address. */
    static Result<std::unique_ptr<LocalListener>> open (const std::string& address, asio::io_context&,
                                                        std::function<void (LocalSocket)>);
    virtual ~LocalListener() = default;
};
}
