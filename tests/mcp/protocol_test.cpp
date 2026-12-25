#include "mcp/protocol/LineReader.h"
#include "mcp/protocol/Protocol.h"
#include "mcp/protocol/ToolDefinitions.h"
#include <catch2/catch_test_macros.hpp>
#include <vector>

using namespace spritz::mcp;

namespace
{
struct FakeTools final : ToolHandler
{
    std::vector<std::pair<ToolCall, Reply>> calls;
    void call (ToolCall c, Reply r) override    { calls.emplace_back (std::move (c), std::move (r)); }
};

struct Client
{
    FakeTools tools;
    std::vector<Json> sent;
    std::unique_ptr<Protocol> protocol = std::make_unique<Protocol> (tools, [this] (std::string m)
    {
        if (m.find ('\n') != std::string::npos) throw std::logic_error ("a line end inside a message");
        sent.push_back (Json::parse (m));
    });

    Json ask (const std::string& message)
    {
        const auto before = sent.size();
        protocol->receive (message);
        return sent.size() > before ? sent.back() : Json();
    }

    void initialize (const char* client = "some-client")
    {
        ask (R"({"jsonrpc":"2.0","id":0,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":")"
             + std::string (client) + R"(","version":"1"}}})");
    }

    static std::string modern (const std::string& method, const std::string& params = "", const std::string& version = "2026-07-28")
    {
        return R"({"jsonrpc":"2.0","id":"a","method":")" + method + R"(","params":{)" + params + (params.empty() ? "" : ",")
                 + R"("_meta":{"io.modelcontextprotocol/protocolVersion":")" + version
                 + R"(","io.modelcontextprotocol/clientInfo":{"name":"new client","version":"1"},"io.modelcontextprotocol/clientCapabilities":{}}}})";
    }
};
}

TEST_CASE ("clients that introduce themselves are served", "[mcp]")
{
    Client c;
    CHECK (c.ask (R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})")["error"]["code"] == -32602);

    const auto reply = c.ask (R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"x","version":"1"}}})");
    CHECK (reply["id"] == 1);
    CHECK (reply["result"]["protocolVersion"] == "2025-06-18");
    CHECK (reply["result"]["capabilities"].contains ("tools"));
    CHECK (reply["result"]["serverInfo"]["name"] == "spritz-dj");

    CHECK (c.ask (R"({"jsonrpc":"2.0","method":"notifications/initialized"})").is_null());
    CHECK (c.ask (R"({"jsonrpc":"2.0","id":2,"method":"ping"})")["result"].empty());

    const auto list = c.ask (R"({"jsonrpc":"2.0","id":3,"method":"tools/list"})")["result"];
    CHECK (list["tools"].size() == 14);
    CHECK (print (list["tools"]).size() < 11500);       // 3.9 to a token, so less than 3,000 of them in every conversation
    CHECK (! list.contains ("ttlMs"));

    // Unknown versions, older or newer, get the latest that has this handshake.
    CHECK (c.ask (R"({"jsonrpc":"2.0","id":4,"method":"initialize","params":{"protocolVersion":"2024-11-05"}})")["result"]["protocolVersion"] == "2025-11-25");
}

TEST_CASE ("clients that describe every request are served without a handshake", "[mcp]")
{
    Client c;
    const auto found = c.ask (Client::modern ("server/discover"))["result"];
    CHECK (found["resultType"] == "complete");
    CHECK (found["supportedVersions"][0] == "2026-07-28");
    CHECK (found["_meta"]["io.modelcontextprotocol/serverInfo"]["name"] == "spritz-dj");
    CHECK (found["ttlMs"] >= 0);
    CHECK (found["cacheScope"] == "public");

    const auto list = c.ask (Client::modern ("tools/list"))["result"];
    CHECK (list["tools"] == toolDefinitions());
    CHECK (list["resultType"] == "complete");
    CHECK (list.contains ("ttlMs"));

    const auto error = c.ask (Client::modern ("tools/list", "", "1900-01-01"))["error"];
    CHECK (error["code"] == -32022);
    CHECK (error["data"]["requested"] == "1900-01-01");
    CHECK (error["data"]["supported"].size() == 3);

    CHECK (c.ask (Client::modern ("ping"))["error"]["code"] == -32601);
    CHECK (c.ask (R"({"jsonrpc":"2.0","id":1,"method":"tools/list","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28"}}})")["error"]["code"] == -32602);

    c.ask (Client::modern ("tools/call", R"("name":"help","arguments":{"topic":"lanes"})"));
    REQUIRE (c.tools.calls.size() == 1);
    CHECK (c.tools.calls[0].first.by.client == "new-client");
    c.tools.calls[0].second ({ "r1" });
    CHECK (c.sent.back()["id"] == "a");
    CHECK (c.sent.back()["result"]["resultType"] == "complete");
    CHECK (c.sent.back()["result"]["content"][0]["text"] == "r1");
}

TEST_CASE ("a client can't pass for the person or the autopilot", "[mcp]")
{
    for (auto [given, expected] : { std::pair ("User", "agent"), std::pair ("", "agent"), std::pair ("a b: c", "a-b--c"), std::pair ("You.", "agent"),
                                    std::pair ("autopilot", "agent"), std::pair ("-human-", "agent"), std::pair ("\u202eyou", "agent") })
    {
        Client c;
        c.initialize (given);
        c.ask (R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"help","arguments":{"topic":"x"}}})");
        CHECK (c.tools.calls.at (0).first.by.name == expected);

        Client renamed;
        renamed.protocol->setName (given, "key");
        renamed.initialize ("claude-code");
        if (*given != 0) CHECK (renamed.protocol->identity().name == expected);
        CHECK (renamed.protocol->identity().client == "claude-code");
    }

    Client c;
    c.protocol->setName ("", "key");
    c.initialize ("claude-code");
    CHECK (c.protocol->identity() == Identity { "claude-code", "claude-code", "key" });
}

TEST_CASE ("pictures come after the text", "[mcp]")
{
    Client c;
    c.initialize();
    c.ask (R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"audition","arguments":{"what":"x8","picture":true,"scripts":["a","b"]}}})");
    c.tools.calls.at (0).second ({ "score 90", false, { std::string ("\x89PNG\0!", 6), "ab", "" } });

    const auto content = c.sent.back()["result"]["content"];
    CHECK (content[0]["text"] == "score 90");
    CHECK (content[1] == Json ({ { "type", "image" }, { "data", "iVBORwAh" }, { "mimeType", "image/png" } }));
    CHECK (content[2]["data"] == "YWI=");
    CHECK (content[3]["data"] == "");
}

TEST_CASE ("progress is reported to those who asked for it, until the end", "[mcp]")
{
    Client c;
    c.initialize();
    const auto call = [&] (const std::string& id, const std::string& meta)
    { c.ask (R"({"jsonrpc":"2.0","id":)" + id + R"(,"method":"tools/call","params":{"name":"wait","arguments":{})" + meta + "}}"); };

    call ("1", "");
    call ("2", R"(,"_meta":{"progressToken":"tok"})");
    const auto before = c.sent.size();
    c.tools.calls.at (0).first.progress (1, 2, "nobody asked");
    CHECK (c.sent.size() == before);

    auto& [asked, reply] = c.tools.calls.at (1);
    asked.progress (1, 4, "listening");
    CHECK (c.sent.back() == Json::parse (R"({"jsonrpc":"2.0","method":"notifications/progress","params":{"progressToken":"tok","progress":1.0,"total":4.0,"message":"listening"}})"));
    asked.progress (1, 4, "the same again");
    CHECK (c.sent.size() == before + 1);
    reply ({ "done" });
    asked.progress (2, 4, "too late");
    CHECK (c.sent.size() == before + 2);
}

TEST_CASE ("malformed messages get an error and do no harm", "[mcp]")
{
    Client c;
    c.initialize();
    const auto codeFor = [&] (const std::string& m) { return c.ask (m)["error"]["code"].get<int>(); };

    CHECK (codeFor ("{") == -32700);
    CHECK (codeFor ("\xff\xfe") == -32700);
    CHECK (codeFor (std::string (500000, '[')) == -32700);
    CHECK (codeFor (R"({"jsonrpc":"2.0","id":1,"method":"ping","params":)" + std::string (1000, '[') + std::string (1000, ']') + "}") == -32700);
    CHECK (codeFor ("[]") == -32600);
    CHECK (codeFor ("3") == -32600);
    CHECK (codeFor (R"({"id":1,"method":"ping"})") == -32600);
    CHECK (codeFor (R"({"jsonrpc":"2.0","id":null,"method":"ping"})") == -32600);
    CHECK (codeFor (R"({"jsonrpc":"2.0","id":1,"method":7})") == -32600);
    CHECK (codeFor (R"({"jsonrpc":"2.0","id":1,"method":"nope"})") == -32601);
    CHECK (codeFor (R"({"jsonrpc":"2.0","id":1,"method":"tools/call"})") == -32602);
    CHECK (codeFor (R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"nope"}})") == -32602);
    CHECK (codeFor (R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"help","arguments":[]}})") == -32602);
    CHECK (c.ask (R"({"jsonrpc":"2.0","id":1,"result":{}})").is_null());
    CHECK (c.ask (R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":{}}})").is_null());

    // Mistakes a model can put right are results, which it gets to see.
    const auto wrong = [&] (const std::string& tool, const std::string& arguments)
    {
        const auto result = c.ask (R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":")" + tool + R"(","arguments":)" + arguments + "}}")["result"];
        CHECK (result["isError"] == true);
        return result["content"][0]["text"].get<std::string>();
    };

    CHECK (wrong ("edit", "{}") == "error: edit needs script; it takes script, label, why, mode, base, late");
    CHECK (wrong ("edit", R"({"script":"x","label":"x","mode":"force"})") == R"(error: edit mode must be one of ["apply","check","propose"])");
    CHECK (wrong ("library", R"({"q":1})") == "error: library q must be text");
    CHECK (wrong ("wait", R"({"seconds":1e300})") == "error: wait seconds must be a whole number from 1 to 3000");
    CHECK (wrong ("library", R"({"query":"x"})") == "error: library has no argument 'query'; it takes q, after, limit, page");
    CHECK (wrong ("audition", R"({"what":"x8","picture":"yes"})") == "error: audition picture must be true or false");
    CHECK (wrong ("audition", R"({"what":"x8","scripts":["a",1]})") == "error: audition scripts must be a list of at most 4 texts");
    CHECK (wrong ("audition", R"({"what":"x8","scripts":["a","a","a","a","a"]})") == "error: audition scripts must be a list of at most 4 texts");
    CHECK (c.tools.calls.empty());
}

TEST_CASE ("what every client sends to its model is short and valid", "[mcp]")
{
    CHECK (std::string (instructions()).size() <= 512);

    // Four characters to a token is close for this kind of text: the aim is less than 3,000.
    CHECK (print (toolDefinitions()).size() < 12500);

    std::vector<std::string> names;
    for (auto& tool : toolDefinitions())
    {
        INFO (tool["name"]);
        names.push_back (tool["name"]);
        CHECK (tool["description"].get<std::string>().size() < 2000);
        CHECK (tool["annotations"].size() == 3);

        const auto& schema = tool["inputSchema"];
        CHECK (schema["type"] == "object");
        CHECK (schema["additionalProperties"] == false);
        for (auto& required : schema["required"]) CHECK (schema["properties"].contains (required.get<std::string>()));

        for (auto& [name, property] : schema["properties"].items())
        {
            CHECK (! property["description"].get<std::string>().empty());
            const std::string type = property["type"];
            CHECK ((type == "string" || type == "boolean" || (type == "integer" && property["minimum"] < property["maximum"])
                    || (type == "array" && property["items"]["type"] == "string" && property.contains ("maxItems"))));
        }
    }

    CHECK (names == std::vector<std::string> { "status", "library", "track", "plan", "edit", "suggest", "audition", "review", "live", "wait", "requests", "session", "jobs", "help" });
}

TEST_CASE ("canceled and abandoned calls are not answered", "[mcp]")
{
    Client c;
    c.initialize();
    const auto call = [&] (int id) { c.ask (R"({"jsonrpc":"2.0","id":)" + std::to_string (id) + R"(,"method":"tools/call","params":{"name":"help","arguments":{"topic":"lanes"}}})"); };
    call (1);
    call (2);
    call (2);
    CHECK (c.sent.back()["error"]["code"] == -32600);       // the id is in use
    REQUIRE (c.tools.calls.size() == 2);

    c.ask (R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":1}})");
    CHECK (*c.tools.calls[0].first.isCanceled);
    const auto before = c.sent.size();
    c.tools.calls[0].second ({ "late" });
    CHECK (c.sent.size() == before);
    CHECK (c.protocol->callsInProgress() == 1);

    c.protocol = nullptr;
    CHECK (*c.tools.calls[1].first.isCanceled);
    c.tools.calls[1].second ({ "later still" });
    CHECK (c.sent.size() == before);
}

TEST_CASE ("lines are found however the bytes arrive", "[mcp]")
{
    std::vector<std::string> lines;
    int tooLong = 0;
    LineReader reader;
    reader.onLine = [&] (std::string_view l) { lines.emplace_back (l); };
    reader.onTooLong = [&] { ++tooLong; };

    for (const char c : std::string ("one\ntwo\r\n\n  \nthree")) reader.push ({ &c, 1 });
    CHECK (lines == std::vector<std::string> { "one", "two\r" });
    reader.finish();
    CHECK (lines.back() == "three");

    for (int i = 0; i < 40; ++i) reader.push (std::string (100000, 'x'));
    reader.push ("\nfour\n");
    CHECK (tooLong == 1);
    CHECK (lines.back() == "four");
}
