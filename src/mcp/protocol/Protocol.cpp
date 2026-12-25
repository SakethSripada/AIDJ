#include "Protocol.h"
#include "mcp/protocol/ToolDefinitions.h"
#include <algorithm>
#include <cctype>

namespace spritz::mcp
{
namespace
{
constexpr const char* modernVersion = "2026-07-28";
constexpr const char* latestLegacyVersion = "2025-11-25";
constexpr const char* olderLegacyVersion = "2025-06-18";

constexpr const char* versionKey = "io.modelcontextprotocol/protocolVersion";
constexpr const char* clientKey = "io.modelcontextprotocol/clientInfo";
constexpr const char* capabilitiesKey = "io.modelcontextprotocol/clientCapabilities";
constexpr const char* serverKey = "io.modelcontextprotocol/serverInfo";

constexpr int parseError = -32700, invalidRequest = -32600, methodNotFound = -32601, invalidParams = -32602, unsupportedVersion = -32022;

Json serverInfo()       { return { { "name", "spritz-dj" }, { "version", SPRITZ_VERSION } }; }
Json capabilities()     { return { { "tools", Json::object() } }; }

/** A member that is an object, or an empty object. */
const Json& objectAt (const Json& parent, const char* name)
{
    static const Json empty = Json::object();
    const auto found = parent.find (name);
    return found != parent.end() && found->is_object() ? *found : empty;
}

/** The bytes as text that JSON can carry. */
std::string base64 (std::string_view bytes)
{
    constexpr std::string_view digits = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string result;
    result.reserve ((bytes.size() + 2) / 3 * 4);

    for (std::size_t i = 0; i < bytes.size(); i += 3)
    {
        const auto at = [&] (std::size_t k) { return k < bytes.size() ? (unsigned) (unsigned char) bytes[k] : 0u; };
        const unsigned three = at (i) << 16 | at (i + 1) << 8 | at (i + 2);
        result += digits[three >> 18];
        result += digits[three >> 12 & 63];
        result += i + 1 < bytes.size() ? digits[three >> 6 & 63] : '=';
        result += i + 2 < bytes.size() ? digits[three & 63] : '=';
    }

    return result;
}
}

std::string safeName (std::string_view given)
{
    std::string name, letters;

    for (const unsigned char c : given.substr (0, 40))
    {
        const bool isPlain = c < 0x80 && std::isalnum (c);
        name += isPlain || c == '.' || c == '_' ? (char) c : '-';
        if (isPlain) letters += (char) std::tolower (c);
    }

    // Compared without punctuation, so that "You." is one of them too.
    constexpr std::string_view reserved[] { "", "you", "user", "human", "person", "autopilot", "auto", "spritz", "spritzdj", "system" };
    return std::find (std::begin (reserved), std::end (reserved), letters) != std::end (reserved) ? "agent" : name;
}

struct Protocol::Request
{
    Json id;
    std::string method;
    const Json& params;
    bool isModern = false;
};

Protocol::Protocol (ToolHandler& t, Send s) : tools (t), send (std::move (s)) {}

Protocol::~Protocol()
{
    for (auto& [id, running] : calls) *running.isCanceled = true;
}

void Protocol::receive (std::string_view text)
{
    const auto message = parse (text);
    if (message.is_discarded())   return fail (nullptr, parseError, "not valid JSON, or nested too deeply");
    if (! message.is_object())    return fail (nullptr, invalidRequest, "expected one JSON-RPC object per line");

    const auto id = message.find ("id");
    const auto method = message.find ("method");
    const bool hasId = id != message.end() && (id->is_string() || id->is_number_integer());

    if (method == message.end() && (message.contains ("result") || message.contains ("error")))
        return;     // a response, but this server never asks anything

    if (message.value ("jsonrpc", Json()) != "2.0" || method == message.end() || ! method->is_string() || (id != message.end() && ! hasId))
        return fail (hasId ? &*id : nullptr, invalidRequest, "not a JSON-RPC 2.0 request");

    const auto& params = objectAt (message, "params");

    if (! hasId)
    {
        if (*method == "notifications/cancelled") cancel (params);
        return;
    }

    const auto& meta = objectAt (params, "_meta");
    Request request { *id, method->get<std::string>(), params, meta.contains (versionKey) };

    if (request.isModern)
    {
        const auto& version = meta[versionKey];

        if (version != modernVersion)
            return fail (&*id, unsupportedVersion, "Unsupported protocol version",
                         { { "supported", Json::array ({ modernVersion, latestLegacyVersion, olderLegacyVersion }) }, { "requested", version } });

        if (const auto c = meta.find (capabilitiesKey); c == meta.end() || ! c->is_object())
            return fail (&*id, invalidParams, std::string ("_meta needs ") + capabilitiesKey);

        introduce (objectAt (meta, clientKey));
    }

    handle (request);
}

void Protocol::rejectTooLong()
{
    fail (nullptr, invalidRequest, "the message is larger than 1 MB; send the change in smaller parts");
}

void Protocol::handle (const Request& r)
{
    if (! r.isModern)
    {
        if (r.method == "initialize")   return initialize (r);
        if (r.method == "ping")         return respond (r, Json::object());

        if (! isInitialized)
            return fail (&r.id, invalidParams, std::string ("send initialize first, or put ") + versionKey + " in _meta. Supported versions: "
                                                   + modernVersion + ", " + latestLegacyVersion + ", " + olderLegacyVersion);
    }

    if (r.method == "tools/call")       return callTool (r);

    // The tools are the same for everyone and only change with the application.
    const auto addCacheHints = [] (Json result)
    {
        result["ttlMs"] = 3600000;
        result["cacheScope"] = "public";
        return result;
    };

    if (r.method == "tools/list")
    {
        Json result { { "tools", toolDefinitions() } };
        return respond (r, r.isModern ? addCacheHints (std::move (result)) : std::move (result));
    }

    if (r.method == "server/discover" && r.isModern)
        return respond (r, addCacheHints ({ { "supportedVersions", Json::array ({ modernVersion, latestLegacyVersion, olderLegacyVersion }) },
                                            { "capabilities", capabilities() }, { "instructions", instructions() } }));

    fail (&r.id, methodNotFound, "Method not found");
}

void Protocol::initialize (const Request& r)
{
    const auto asked = r.params.value ("protocolVersion", Json());
    const bool isKnown = asked == latestLegacyVersion || asked == olderLegacyVersion;

    isInitialized = true;
    introduce (objectAt (r.params, "clientInfo"));

    // A client that can't use the version offered here disconnects, as the protocol asks of it.
    respond (r, { { "protocolVersion", isKnown ? asked : Json (latestLegacyVersion) }, { "capabilities", capabilities() },
                  { "serverInfo", serverInfo() }, { "instructions", instructions() } });
}

void Protocol::callTool (const Request& r)
{
    const auto name = r.params.value ("name", Json());
    const auto* tool = name.is_string() ? findTool (name.get_ref<const std::string&>()) : nullptr;

    if (tool == nullptr)
        return fail (&r.id, invalidParams, "Unknown tool: " + print (name).substr (0, 60));

    const auto given = r.params.find ("arguments");
    if (given != r.params.end() && ! given->is_object())
        return fail (&r.id, invalidParams, "arguments must be an object");

    const auto key = print (r.id);
    if (calls.count (key) > 0)
        return fail (&r.id, invalidRequest, "a request with this id is still running");

    ToolCall call { name.get<std::string>(), objectAt (r.params, "arguments"), who };
    auto token = objectAt (r.params, "_meta").value ("progressToken", Json());

    if (token.is_string() || token.is_number_integer())
        call.progress = [weak = std::weak_ptr (self), key] (double done, double total, std::string message)
        {
            if (const auto alive = weak.lock()) (*alive)->reportProgress (key, done, total, std::move (message));
        };

    calls[key] = { call.isCanceled, std::move (token) };

    // The request refers to the message, which is gone by the time a slow tool replies.
    const auto reply = [weak = std::weak_ptr (self), key, id = r.id, isModern = r.isModern] (ToolResult result)
    {
        const auto alive = weak.lock();
        if (alive == nullptr) return;
        auto& protocol = **alive;
        if (protocol.calls.erase (key) == 0) return;      // canceled

        Json content { { "content", Json::array ({ { { "type", "text" }, { "text", std::move (result.text) } } }) } };
        for (auto& picture : result.pictures)
            content["content"].push_back ({ { "type", "image" }, { "data", base64 (picture) }, { "mimeType", "image/png" } });
        if (result.isError) content["isError"] = true;
        protocol.respond ({ id, {}, Json::object(), isModern }, std::move (content));
    };

    if (auto status = checkArguments (*tool, call.arguments); ! status)
        return reply ({ "error: " + call.tool + " " + status.error().message, true });

    tools.call (std::move (call), reply);
}

void Protocol::cancel (const Json& params)
{
    const auto call = calls.find (print (params.value ("requestId", Json())));
    if (call == calls.end()) return;
    *call->second.isCanceled = true;
    calls.erase (call);
}

void Protocol::reportProgress (const std::string& key, double done, double total, std::string message)
{
    const auto call = calls.find (key);
    if (call == calls.end() || done <= call->second.progress) return;       // finished, or not further than before
    call->second.progress = done;

    Json params { { "progressToken", call->second.progressToken }, { "progress", done }, { "total", total } };
    if (! message.empty()) params["message"] = std::move (message);
    send (print ({ { "jsonrpc", "2.0" }, { "method", "notifications/progress" }, { "params", std::move (params) } }));
}

void Protocol::setName (std::string_view name, std::string key)
{
    hasOwnName = ! name.empty();
    who.name = safeName (hasOwnName ? name : std::string_view (who.client));
    who.key = std::move (key);
}

void Protocol::introduce (const Json& info)
{
    const auto given = info.find ("name");
    who.client = safeName (given != info.end() && given->is_string() ? given->get_ref<const std::string&>() : std::string());
    if (! hasOwnName) who.name = who.client;
    hasClient = true;
}

void Protocol::respond (const Request& r, Json result)
{
    if (r.isModern)
    {
        result["resultType"] = "complete";
        result["_meta"] = { { serverKey, serverInfo() } };
    }

    send (print ({ { "jsonrpc", "2.0" }, { "id", r.id }, { "result", std::move (result) } }));
}

void Protocol::fail (const Json* id, int code, const std::string& message, Json data)
{
    Json error { { "code", code }, { "message", message } };
    if (! data.is_null()) error["data"] = std::move (data);

    Json response { { "jsonrpc", "2.0" } };
    if (id != nullptr) response["id"] = *id;
    response["error"] = std::move (error);
    send (print (response));
}
}
