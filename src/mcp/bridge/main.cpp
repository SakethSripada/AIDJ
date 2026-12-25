#include "AgentKey.h"
#include "Bridge.h"
#include <chrono>
#include <csignal>
#include <cstdio>
#include <semaphore>
#include <thread>

#ifdef _WIN32
 #include <fcntl.h>
 #include <io.h>
#endif

// The program that MCP clients start. Only messages of the protocol may go to stdout.
namespace
{
constexpr const char* usage =
    "spritz-dj-mcp connects an MCP client to the running Spritz DJ. Clients start it; it isn't for use by hand.\n"
    "  --as <name>          what Spritz DJ calls this agent and remembers its permission by\n"
    "  --socket <address>   where Spritz DJ listens, if not in the usual place\n"
    "  --version\n";

void writeLine (std::string message)
{
    message += '\n';
    if (std::fwrite (message.data(), 1, message.size(), stdout) != message.size() || std::fflush (stdout) != 0)
        std::_Exit (0);     // the client has gone
}
}

int main (int argc, char** argv)
{
    std::string address, name;

    for (int i = 1; i < argc; ++i)
    {
        const std::string option (argv[i]);

        if (option == "--socket" && i + 1 < argc)   { address = argv[++i]; }
        else if (option == "--as" && i + 1 < argc)  { name = argv[++i]; }
        else if (option == "--version")             { std::fputs ("spritz-dj-mcp " SPRITZ_VERSION "\n", stderr); return 0; }
        else                                        { std::fputs (usage, stderr); return option == "--help" ? 0 : 2; }
    }

#ifdef _WIN32
    _setmode (_fileno (stdin), _O_BINARY);
    _setmode (_fileno (stdout), _O_BINARY);
#else
    std::signal (SIGPIPE, SIG_IGN);
#endif

    asio::io_context context;
    spritz::mcp::Bridge bridge (address.empty() ? spritz::mcp::defaultAddress() : address, name,
                              spritz::mcp::agentKey (name, spritz::mcp::agentKeyFolder()), context, writeLine);
    std::counting_semaphore<64> room (64);      // messages read but not passed on yet
    bool isInputClosed = false;

    // Not every system can wait for stdin and a socket together, so stdin has a thread.
    std::thread input ([&]
    {
        spritz::mcp::LineReader reader;
        const auto pass = [&] (auto work) { room.acquire(); asio::post (context, [&, work] { work(); room.release(); }); };
        reader.onLine = [&] (std::string_view line) { pass ([&, message = std::string (line)] { bridge.receive (message); }); };
        reader.onTooLong = [&] { pass ([&] { bridge.rejectTooLong(); }); };

        std::array<char, 16384> buffer;
#ifdef _WIN32
        const auto read = [&] { return (long) _read (0, buffer.data(), (unsigned) buffer.size()); };
#else
        const auto read = [&] { return (long) ::read (0, buffer.data(), buffer.size()); };
#endif
        for (auto size = read(); size > 0; size = read()) reader.push ({ buffer.data(), (std::size_t) size });

        reader.finish();
        asio::post (context, [&] { isInputClosed = true; });
    });

    const auto keepRunning = asio::make_work_guard (context);
    while (! isInputClosed) context.run_one();

    // The client has nothing more to ask. It may still want the answers to what it asked last.
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds (2);
    while (bridge.unanswered() > 0 && context.run_one_until (deadline) > 0) {}

    input.join();
    return 0;
}
