#pragma once

#include "FakeHost.h"
#include "control/Tools.h"
#include "mcp/protocol/ToolDefinitions.h"
#include <functional>
#include <future>

namespace spritz::control::test
{
/** Calls the tools as the MCP server does, and waits for the replies. */
class Desk
{
public:
    /** What a person does in the window: gives the agent that joined last a permission. */
    using Permit = std::function<void (session::Permission)>;

    explicit Desk (FakeHost& h, std::string file = {})
        : Desk (h, [&h] (auto p) { h.change ([p] (session::State& s) { if (! s.agents.empty()) s.agents.back().permission = p; }); }, std::move (file)) {}
    Desk (Host& h, Permit p, std::string file) : permit (std::move (p)), tools (h, std::move (file)) {}

    std::uint64_t join (const std::string& name, session::Permission p, const std::string& client = "claude-ai", const std::string& key = {})
    {
        const auto id = ++last;
        names[id] = { name, client, key };
        tools.joined (id, names[id]);
        call (id, "help", { { "topic", "edit" } });         // so that it has joined
        permit (p);
        return id;
    }

    void leave (std::uint64_t id)       { tools.left (id); }

    std::future<mcp::ToolResult> begin (std::uint64_t id, const std::string& tool, mcp::Json arguments, mcp::ToolCall* copy = nullptr,
                                        std::function<void (double, double, std::string)> progress = [] (double, double, std::string) {})
    {
        const auto* definition = mcp::findTool (tool);
        if (definition == nullptr) throw std::runtime_error ("no tool " + tool);
        if (const auto ok = mcp::checkArguments (*definition, arguments); ! ok) throw std::runtime_error (tool + ": " + ok.error().message);

        mcp::ToolCall c { tool, std::move (arguments), names[id], id };
        c.progress = std::move (progress);
        if (copy != nullptr) *copy = c;
        auto promise = std::make_shared<std::promise<mcp::ToolResult>>();
        auto future = promise->get_future();
        tools.call (std::move (c), [promise] (mcp::ToolResult r) { promise->set_value (std::move (r)); });
        return future;
    }

    mcp::ToolResult call (std::uint64_t id, const std::string& tool, mcp::Json arguments = mcp::Json::object())
    {
        auto reply = begin (id, tool, std::move (arguments));
        if (reply.wait_for (std::chrono::seconds (20)) != std::future_status::ready) throw std::runtime_error (tool + " didn't reply");
        return reply.get();
    }

private:
    Permit permit;
    Tools tools;
    std::map<std::uint64_t, mcp::Identity> names;
    std::uint64_t last = 0;
};
}
