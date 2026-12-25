#ifndef _WIN32

#include "LocalSocket.h"
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

namespace spritz::mcp
{
namespace
{
using Unix = asio::local::stream_protocol;

std::string folderOf (const std::string& path)
{
    const auto slash = path.rfind ('/');
    return slash == std::string::npos ? "." : slash == 0 ? "/" : path.substr (0, slash);
}

/** Only the folder keeps others out everywhere: some systems ignore the mode of the socket itself. */
Status makePrivateFolder (const std::string& folder)
{
    if (mkdir (folder.c_str(), 0700) != 0 && errno != EEXIST)
        return Error { "can't create " + folder + ": " + std::error_code (errno, std::generic_category()).message() };

    struct stat info {};
    if (lstat (folder.c_str(), &info) != 0 || ! S_ISDIR (info.st_mode) || info.st_uid != geteuid() || (info.st_mode & 077) != 0)
        return Error { folder + " must be a folder that only you can open" };

    return Ok {};
}

bool isOwnUser (Unix::socket& socket)
{
#ifdef __linux__
    ucred peer {};
    socklen_t size = sizeof (peer);
    return getsockopt (socket.native_handle(), SOL_SOCKET, SO_PEERCRED, &peer, &size) == 0 && peer.uid == geteuid();
#else
    uid_t user = 0;
    gid_t group = 0;
    return getpeereid (socket.native_handle(), &user, &group) == 0 && user == geteuid();
#endif
}

bool fits (const std::string& address)      { return ! address.empty() && address.size() < sizeof (sockaddr_un::sun_path); }

class UnixListener final : public LocalListener
{
public:
    UnixListener (std::string p, asio::io_context& context, std::function<void (LocalSocket)> f)
        : path (std::move (p)), acceptor (context), retry (context), onClient (std::move (f)) {}

    ~UnixListener() override
    {
        // Another instance may have replaced the file since.
        struct stat now {};
        if (isListening && lstat (path.c_str(), &now) == 0 && now.st_ino == file.st_ino && now.st_dev == file.st_dev)
            unlink (path.c_str());
    }

    Status listen()
    {
        asio::error_code error;
        acceptor.open (Unix(), error);
        if (! error) acceptor.bind (Unix::endpoint (path), error);
        if (! error && chmod (path.c_str(), 0600) != 0) error.assign (errno, asio::error::get_system_category());
        if (! error) acceptor.listen (64, error);
        if (error) return Error { "can't listen at " + path + ": " + error.message() };

        isListening = lstat (path.c_str(), &file) == 0;
        accept();
        return Ok {};
    }

private:
    std::string path;
    Unix::acceptor acceptor;
    asio::steady_timer retry;
    std::function<void (LocalSocket)> onClient;
    struct stat file {};
    bool isListening = false;

    void accept()
    {
        acceptor.async_accept ([this] (asio::error_code error, Unix::socket socket)
        {
            if (error == asio::error::operation_aborted) return;

            if (! error)
            {
                if (isOwnUser (socket)) onClient (std::move (socket));
                return accept();
            }

            // On macOS, a client that had left again before its turn came.
            if (error == asio::error::invalid_argument) return accept();

            // Out of file handles, most likely. Trying again at once would keep a core busy.
            retry.expires_after (std::chrono::seconds (1));
            retry.async_wait ([this] (asio::error_code e) { if (! e) accept(); });
        });
    }
};
}

std::string defaultAddress()
{
    if (const auto* path = std::getenv ("SPRITZ_DJ_SOCKET"); path != nullptr && *path != 0) return path;

    // A client may start with fewer variables than the desktop session has, so this
    // must not depend on XDG_RUNTIME_DIR or TMPDIR: both programs have to find the same place.
    return "/tmp/spritz-dj-" + std::to_string (geteuid()) + "/mcp.sock";
}

Result<LocalSocket> connectTo (const std::string& address, asio::io_context& context)
{
    if (! fits (address)) return Error { "the socket path is empty or too long: " + address };

    asio::error_code error;
    LocalSocket socket (context);
    socket.open (Unix(), error);
    if (! error) socket.native_non_blocking (true, error);      // or a program that hangs would hang this one too

    const Unix::endpoint endpoint (address);
    const auto connects = [&] { return ::connect (socket.native_handle(), endpoint.data(), (socklen_t) endpoint.size()) == 0; };
    bool isConnected = ! error && connects();

    // Its queue of new clients is full. That passes unless the program hangs.
    for (int i = 0; i < 20 && ! isConnected && errno == EAGAIN; ++i)
    {
        usleep (10000);
        isConnected = connects();
    }

    if (! isConnected) return Error { "nothing listens at " + address };
    if (! isOwnUser (socket)) return Error { address + " belongs to another user" };
    return socket;
}

Result<std::unique_ptr<LocalListener>> LocalListener::open (const std::string& address, asio::io_context& context, std::function<void (LocalSocket)> onClient)
{
    if (! fits (address)) return Error { "the socket path is empty or too long: " + address };
    if (auto status = makePrivateFolder (folderOf (address)); ! status) return status.error();

    // A program that crashed leaves its socket behind.
    struct stat info {};
    if (lstat (address.c_str(), &info) == 0)
    {
        if (connectTo (address, context)) return Error { "another window of the application is already serving agents" };
        if (! S_ISSOCK (info.st_mode))    return Error { address + " is in the way: it isn't a socket" };
        unlink (address.c_str());
    }

    auto listener = std::make_unique<UnixListener> (address, context, std::move (onClient));
    if (auto status = listener->listen(); ! status) return status.error();
    return std::unique_ptr<LocalListener> (std::move (listener));
}
}

#endif
