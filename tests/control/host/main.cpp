#include "../FakeHost.h"
#include "control/Tools.h"
#include "mcp/Server.h"
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>

/** spritz_control_host <address> <decisions>: the real tools and server over a set without sound,
    which plays in real time until the input ends. For the end-to-end test. */
int main (int count, char** given)
{
    using namespace spritz::control;
    if (count < 3) return EXIT_FAILURE;

    test::FakeHost host;
    Tools tools (host, given[2]);
    spritz::mcp::Server server (tools);
    if (const auto started = server.start (given[1]); ! started)
    {
        std::cerr << started.error().message << '\n';
        return EXIT_FAILURE;
    }

    std::cout << "listening" << std::endl;
    std::atomic<bool> isOver { false };
    std::thread clock ([&] { while (! isOver) { std::this_thread::sleep_for (std::chrono::milliseconds (20)); host.advance (0.02); } });

    // What a person would do in the window.
    for (std::string line; std::getline (std::cin, line);)
    {
        if (const auto p = findPermission (line)) host.allow (*p);
        else if (line.starts_with ("request ")) host.log (spritz::session::LogEntry::Kind::request, "", line.substr (8));
        std::cout << "done" << std::endl;
    }

    isOver = true;
    clock.join();
    return EXIT_SUCCESS;
}
