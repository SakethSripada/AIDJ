#include "Bridge.h"
#include "mcp/protocol/ToolDefinitions.h"

namespace spritz::mcp
{
namespace
{
/** For the introduction when it is repeated. The client doesn't see the reply. */
constexpr const char* introductionId = "spritz-dj-mcp:initialize";

/** The id as text, or nothing if the message is not a request or a reply. */
std::string idOf (const Json& message)
{
    if (! message.is_object()) return {};
    const auto id = message.find ("id");
    return id != message.end() && (id->is_string() || id->is_number_integer()) ? print (*id) : std::string();
}

std::string methodOf (const Json& message)
{
    if (! message.is_object()) return {};
    const auto method = message.find ("method");
    return method != message.end() && method->is_string() ? method->get<std::string>() : std::string();
}
}

Bridge::Bridge (std::string a, std::string n, std::string k, asio::io_context& c, Protocol::Send send)
    : address (std::move (a)), name (std::move (n)), key (std::move (k)), context (c), toClient (std::move (send)),
      offline (*this, [this] (std::string message) { if (! isOfflineMuted) toClient (std::move (message)); }) {}

Bridge::~Bridge()
{
    if (application != nullptr) application->close();
}

void Bridge::receive (const std::string& message)
{
    const auto json = parse (message);
    const auto method = methodOf (json);
    if (method.starts_with ("spritz-dj/")) return;       // the bridge's own messages; a client can't name itself this way

    const bool isConnected = connect();

    if (method == "initialize")
    {
        // Both sides have to know the client, whichever of them answers it now.
        introduction = message;
        isOfflineMuted = isConnected;
        offline.receive (message);
        isOfflineMuted = false;
    }
    else if (! isConnected)
    {
        offline.receive (message);
    }

    if (! isConnected) return;

    if (method == "notifications/cancelled" && json.contains ("params") && json["params"].contains ("requestId"))
        pending.erase (print (json["params"]["requestId"]));

    if (const auto id = idOf (json); ! id.empty() && ! method.empty())
        pending[id] = message;

    application->send (message);
}

bool Bridge::connect()
{
    if (application != nullptr) return true;

    auto socket = connectTo (address, context);
    if (! socket)
    {
        return false;
    }

    application = std::make_shared<MessageStream> (std::move (*socket));
    application->start ({ [this] (std::string_view message) { receiveFromApplication (message); },
                          [this] { lost(); },
                          [this] { lost(); } });

    application->send (print ({ { "jsonrpc", "2.0" }, { "method", "spritz-dj/hello" }, { "params", { { "name", name }, { "key", key } } } }));

    if (! introduction.empty())
    {
        auto again = parse (introduction);
        again["id"] = introductionId;
        application->send (print (again));
    }

    return true;
}

void Bridge::receiveFromApplication (std::string_view message)
{
    const auto id = idOf (parse (message));
    if (id == print (introductionId)) return;
    pending.erase (id);
    toClient (std::string (message));
}

void Bridge::lost()
{
    application->close();
    application = nullptr;
    wasLost = true;
    for (auto& [id, message] : std::exchange (pending, {})) offline.receive (message);
    wasLost = false;
}

void Bridge::call (ToolCall c, Reply reply)
{
    if (! wasLost)
        return reply ({ "error: Spritz DJ isn't running. Ask the user to open it, then try again", true });

    const bool onlyReads = (*findTool (c.tool))["annotations"]["readOnlyHint"].get<bool>();
    reply ({ onlyReads ? "error: Spritz DJ closed before it answered. Read status when it is back"
                       : "error: Spritz DJ closed before it answered, so the change may or may not have been made. Read status and plan when it is back", true });
}
}
