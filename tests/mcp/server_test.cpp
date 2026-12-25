#include "mcp/Server.h"
#include "mcp/bridge/AgentKey.h"
#include "mcp/bridge/Bridge.h"
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <future>
#include <mutex>
#include <random>
#include <thread>

#ifndef _WIN32
 #include <sys/stat.h>
#endif

using namespace spritz::mcp;
namespace fs = std::filesystem;
using namespace std::chrono_literals;

namespace
{
/** Answers from another thread, as the real tools do. "slow" waits until it is told or canceled. */
struct Echo final : ToolHandler
{
    ~Echo() override { for (auto& t : threads) t.join(); }

    void joined (std::uint64_t connection, const Identity& who) override    { const std::scoped_lock lock (mutex); present[connection] = who; }
    void left (std::uint64_t connection) override                           { const std::scoped_lock lock (mutex); present.erase (connection); }

    void call (ToolCall c, Reply reply) override
    {
        const std::scoped_lock lock (mutex);
        ++calls;
        if (present.count (c.connection) == 0) strangers = true;
        const std::string topic = c.arguments.value (c.tool == "help" ? "topic" : "script", "");
        if (topic != "slow") return reply ({ topic });

        threads.emplace_back ([this, call = std::move (c), reply]
        {
            for (int i = 0; ! *call.isCanceled && ! finish; ++i) { call.progress (i, 1000, ""); std::this_thread::sleep_for (2ms); }
            wasCanceled = call.isCanceled->load();
            reply ({ "slept" });
        });
    }

    std::map<std::uint64_t, Identity> who()     { const std::scoped_lock lock (mutex); return present; }

    std::mutex mutex;
    std::map<std::uint64_t, Identity> present;
    std::vector<std::thread> threads;
    std::atomic<int> calls { 0 };
    std::atomic<bool> finish { false }, wasCanceled { false }, strangers { false };
};

template <class Check>
bool eventually (Check check)
{
    for (int i = 0; i < 500; ++i, std::this_thread::sleep_for (10ms))
        if (check()) return true;
    return false;
}

struct Fixture
{
    std::string name = "spritz-test-" + std::to_string (std::random_device {}());
    fs::path folder = fs::temp_directory_path() / name;
#ifdef _WIN32
    std::string address = "\\\\.\\pipe\\" + name;
#else
    std::string address = (folder / "mcp.sock").string();
#endif
    Echo tools;
    std::unique_ptr<Server> server;

    ~Fixture()
    {
        tools.finish = true;
        server = nullptr;
        CHECK (! tools.strangers);
        fs::remove_all (folder);
    }

    /** Returns what went wrong. */
    std::string start (std::unique_ptr<Server>& s)
    {
        s = std::make_unique<Server> (tools);
        const auto status = s->start (address);
        return status ? std::string() : status.error().message;
    }
};

struct TestClient
{
    asio::io_context context;
    LocalSocket socket;
    std::string received;

    explicit TestClient (const std::string& address) : socket (open (address, context)) {}

    static LocalSocket open (const std::string& address, asio::io_context& c)
    {
        auto s = connectTo (address, c);
        if (! s) throw std::runtime_error (s.error().message);
        return std::move (*s);
    }

    void send (const std::string& text)     { asio::write (socket, asio::buffer (text)); }

    std::string line()
    {
        const auto size = asio::read_until (socket, asio::dynamic_buffer (received), '\n');
        const auto result = received.substr (0, size - 1);
        received.erase (0, size);
        return result;
    }
};

std::string help (int id, const std::string& topic = "x", const std::string& client = "tester")
{
    return R"({"jsonrpc":"2.0","id":)" + std::to_string (id) + R"(,"method":"tools/call","params":{"name":"help","arguments":{"topic":")" + topic
             + R"("},"_meta":{"progressToken":7,"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientInfo":{"name":")" + client
             + R"("},"io.modelcontextprotocol/clientCapabilities":{}}}})" + "\n";
}

/** The bridge, with the thread that main() gives it. */
struct BridgeClient
{
    std::vector<Json> sent;
    asio::io_context context;
    Bridge bridge;

    BridgeClient (const std::string& address, const std::string& name, const std::string& key = "k")
        : bridge (address, name, key, context, [this] (std::string m) { sent.push_back (Json::parse (m)); }) {}

    Json ask (const std::string& message)
    {
        const auto before = sent.size();
        bridge.receive (message);
        return reply (before);
    }

    Json reply (std::size_t after)
    {
        for (int i = 0; i < 500; ++i)
        {
            while (after < sent.size() && ! sent[after].contains ("id")) ++after;
            if (after < sent.size()) return sent[after];
            context.restart();
            context.run_for (10ms);
        }
        return {};
    }

    static std::string textOf (const Json& reply)       { return reply["result"]["content"][0]["text"]; }
};
}

TEST_CASE_METHOD (Fixture, "calls are answered through the socket in order", "[mcp]")
{
    REQUIRE (start (server) == "");
    TestClient client (address);

    // More than may be unanswered, so some have to wait.
    std::string all;
    for (int i = 0; i < 200; ++i) all += help (i, std::to_string (i));
    const auto writing = std::async (std::launch::async, [&] { client.send (all); });

    for (int i = 0; i < 200; ++i)
        REQUIRE (Json::parse (client.line())["id"] == i);

    CHECK (tools.calls == 200);
}

TEST_CASE_METHOD (Fixture, "bad input and sudden disconnects don't disturb other clients", "[mcp]")
{
    REQUIRE (start (server) == "");
    TestClient steady (address);

    for (int i = 0; i < 40; ++i)
    {
        TestClient rude (address);
        rude.send (help (1) + "{\"half\": ");
    }

    // The server refuses more clients than it can hold, so wait for the rude ones to be gone.
    steady.send (help (1));
    steady.line();
    REQUIRE (eventually ([&] { return tools.who().size() == 1; }));

    TestClient noisy (address);
    const auto writing = std::async (std::launch::async, [&] { noisy.send (std::string (3 << 20, 'x') + "\n" + help (5)); });
    CHECK (noisy.line().find ("larger than 1 MB") != std::string::npos);
    CHECK (Json::parse (noisy.line())["id"] == 5);

    steady.send (help (7, "still here"));
    CHECK (steady.line().find ("still here") != std::string::npos);
}

TEST_CASE_METHOD (Fixture, "every connection has an identity of its own", "[mcp]")
{
    REQUIRE (start (server) == "");

    TestClient direct (address);
    direct.send (R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"clientInfo":{"name":"claude-code"}}})" "\n");
    REQUIRE (eventually ([&] { return tools.who().size() == 1; }));
    CHECK (tools.who().begin()->second == Identity { "claude-code", "claude-code", "" });

    BridgeClient named (address, "critic", "secret");
    CHECK (named.textOf (named.ask (help (1, "x", "gemini-cli"))) == "x");
    CHECK (tools.who().rbegin()->second == Identity { "critic", "gemini-cli", "secret" });

    // Neither through the bridge nor later on a connection can a client take another name or key.
    named.bridge.receive (R"({"jsonrpc":"2.0","method":"spritz-dj/hello","params":{"name":"boss","key":"other"}})");
    direct.send (R"({"jsonrpc":"2.0","method":"spritz-dj/hello","params":{"name":"boss","key":"other"}})" "\n" + help (2, "y", "claude-code"));
    direct.line();
    direct.line();
    named.ask (help (2));
    CHECK (tools.who().begin()->second.name == "claude-code");
    CHECK (tools.who().rbegin()->second.key == "secret");
}

TEST_CASE_METHOD (Fixture, "a slow call reports progress and doesn't hold up others", "[mcp]")
{
    REQUIRE (start (server) == "");
    TestClient client (address);
    client.send (help (1, "slow"));
    CHECK (Json::parse (client.line())["params"]["progressToken"] == 7);

    TestClient other (address);
    other.send (help (1, "quick"));
    CHECK (other.line().find ("quick") != std::string::npos);

    SECTION ("until it is canceled")
    {
        client.send (R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":1}})" "\n");
        CHECK (eventually ([&] { return tools.wasCanceled.load(); }));
    }

    SECTION ("until the client goes away")
    {
        client.socket.close();
        CHECK (eventually ([&] { return tools.wasCanceled.load(); }));
    }

    SECTION ("until the server does")
    {
        server = nullptr;
        CHECK (eventually ([&] { return tools.wasCanceled.load(); }));
        CHECK (tools.who().empty());
    }
}

TEST_CASE_METHOD (Fixture, "client and application may start, stop and come back in any order", "[mcp]")
{
    BridgeClient client (address, "claude");
    const auto hello = client.ask (R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","clientInfo":{"name":"claude-ai"}}})");
    CHECK (hello["result"]["serverInfo"]["name"] == "spritz-dj");
    CHECK (client.ask (R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})")["result"]["tools"].size() == 14);

    const auto call = [&] (const std::string& topic, const std::string& tool = "help", const std::string& more = "")
    { return R"({"jsonrpc":"2.0","id":"c","method":"tools/call","params":{"name":")" + tool + R"(","arguments":{"topic":")" + topic + "\"" + more + "}}}"; };

    CHECK (client.textOf (client.ask (call ("a"))).find ("Spritz DJ isn't running") != std::string::npos);

    for (int round = 0; round < 3; ++round)
    {
        REQUIRE (start (server) == "");
        CHECK (client.textOf (client.ask (call ("a"))) == "a");
        CHECK (tools.who().begin()->second == Identity { "claude", "claude-ai", "k" });

        const auto before = client.sent.size();
        client.bridge.receive (call ("slow"));
        client.context.restart();
        client.context.run_for (30ms);
        server = nullptr;
        CHECK (client.textOf (client.reply (before)) == "error: Spritz DJ closed before it answered. Read status when it is back");
    }

    REQUIRE (start (server) == "");
    client.ask (call ("a"));
    const auto before = client.sent.size();
    client.bridge.receive (R"({"jsonrpc":"2.0","id":"c","method":"tools/call","params":{"name":"session","arguments":{"script":"slow"}}})");
    server = nullptr;
    CHECK (client.textOf (client.reply (before)).find ("may or may not have been made") != std::string::npos);
}

TEST_CASE_METHOD (Fixture, "a name keeps its key, and only the user can read it", "[mcp]")
{
    const auto keys = (folder / "keys").string();
    std::vector<std::future<std::string>> together;
    for (int i = 0; i < 8; ++i) together.push_back (std::async (std::launch::async, [&] { return agentKey ("claude", keys); }));

    const auto key = agentKey ("claude", keys);
    CHECK (key.size() == 32);
    for (auto& other : together) CHECK (other.get() == key);
    CHECK (agentKey ("critic", keys) != key);
    CHECK (agentKey ("", keys).size() == 32);
    CHECK (agentKey ("../../etc/passwd", keys).size() == 32);
    CHECK (agentKey ("x", "").empty());
    CHECK (std::distance (fs::directory_iterator (keys), {}) == 4);

#ifndef _WIN32
    struct stat info {};
    REQUIRE (stat ((keys + "/claude.key").c_str(), &info) == 0);
    CHECK ((info.st_mode & 0777) == 0600);
    REQUIRE (stat (keys.c_str(), &info) == 0);
    CHECK ((info.st_mode & 0777) == 0700);
#endif
}

#ifndef _WIN32
TEST_CASE_METHOD (Fixture, "only the user can reach the socket", "[mcp]")
{
    REQUIRE (start (server) == "");

    struct stat info {};
    REQUIRE (stat (address.c_str(), &info) == 0);
    CHECK ((info.st_mode & 0777) == 0600);
    REQUIRE (stat (folder.c_str(), &info) == 0);
    CHECK ((info.st_mode & 0777) == 0700);

    std::unique_ptr<Server> second;
    CHECK (start (second).find ("already serving") != std::string::npos);
    second = nullptr;
    TestClient stillThere (address);

    server = nullptr;
    CHECK (! fs::exists (address));
    chmod (folder.c_str(), 0755);
    CHECK (start (server).find ("only you can open") != std::string::npos);
}

TEST_CASE_METHOD (Fixture, "a socket left by a crash is replaced", "[mcp]")
{
    fs::create_directories (folder);
    chmod (folder.c_str(), 0700);
    asio::io_context context;
    { asio::local::stream_protocol::acceptor crashed (context, address); }
    REQUIRE (fs::exists (address));
    CHECK (start (server) == "");
}
#endif
