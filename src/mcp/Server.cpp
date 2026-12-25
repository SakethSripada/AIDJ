#include "Server.h"
#include "mcp/protocol/MessageStream.h"
#include <map>
#include <thread>

namespace spritz::mcp
{
namespace
{
/** Outlives the server for as long as somebody still has a reply to give. */
using Context = std::shared_ptr<asio::io_context>;

/** Between one client's protocol and the tools: says whose call it is, and brings replies from whichever
    thread back to the network's. */
struct Desk final : ToolHandler
{
    Desk (ToolHandler& t, const Context& c, std::uint64_t n) : tools (t), context (c), number (n) {}
    ~Desk() override                        { if (hasJoined) tools.left (number); }

    void join (const Identity& who)
    {
        if (! std::exchange (hasJoined, true)) tools.joined (number, who);
    }

    void call (ToolCall c, Reply reply) override
    {
        join (c.by);
        c.connection = number;
        c.progress = [weak = context, tell = std::move (c.progress)] (double done, double total, std::string message)
        {
            if (const auto alive = weak.lock())
                asio::post (*alive, [tell, done, total, m = std::move (message)] { tell (done, total, m); });
        };

        tools.call (std::move (c), [weak = context, reply = std::move (reply)] (ToolResult result)
        {
            if (const auto alive = weak.lock())
                asio::post (*alive, [reply, r = std::move (result)]() mutable { reply (std::move (r)); });
        });
    }

private:
    ToolHandler& tools;
    std::weak_ptr<asio::io_context> context;
    const std::uint64_t number;
    bool hasJoined = false;
};

/** One client. Network thread only. */
struct Client
{
    Client (LocalSocket socket, ToolHandler& tools, const Context& context, std::uint64_t number, std::function<void()> onClosed)
        : desk (tools, context, number),
          stream (std::make_shared<MessageStream> (std::move (socket))),
          protocol (desk, [this] (std::string message) { stream->send (std::move (message)); applyLimit(); })
    {
        stream->start ({ [this] (std::string_view message) { receive (message); },
                         [this] { protocol.rejectTooLong(); },
                         std::move (onClosed),
                         [this] { applyLimit(); } });
    }

    ~Client()               { stream->close(); }

private:
    Desk desk;
    std::shared_ptr<MessageStream> stream;
    Protocol protocol;
    bool isFirstMessage = true;

    void receive (std::string_view message)
    {
        // The bridge speaks first, before it passes on anything that the client wrote.
        if (std::exchange (isFirstMessage, false) && acceptHello (message)) return;

        protocol.receive (message);
        if (protocol.isIntroduced()) desk.join (protocol.identity());
        applyLimit();
    }

    bool acceptHello (std::string_view message)
    {
        const auto json = parse (message);
        if (! json.is_object() || json.value ("method", Json()) != "spritz-dj/hello") return false;

        const auto params = json.value ("params", Json());
        const auto textAt = [&] (const char* name)
        {
            const auto value = params.is_object() ? params.value (name, Json()) : Json();
            return value.is_string() ? value.get<std::string>() : std::string();
        };

        protocol.setName (textAt ("name"), textAt ("key").substr (0, 64));
        return true;
    }

    void applyLimit()       { stream->setPaused (protocol.callsInProgress() + stream->unsentMessages() >= Server::maxUnanswered); }
};
}

struct Server::Network
{
    explicit Network (ToolHandler& t) : tools (t) {}

    ~Network()
    {
        context->stop();
        if (thread.joinable()) thread.join();       // brief: nothing on it ever waits
    }

    ToolHandler& tools;
    Context context = std::make_shared<asio::io_context>();
    std::unique_ptr<LocalListener> listener;
    std::map<std::uint64_t, Client> clients;
    std::uint64_t lastNumber = 0;
    std::thread thread;

    void add (LocalSocket socket)
    {
        if (clients.size() >= maxClients) return;       // which closes it

        const auto number = ++lastNumber;
        clients.try_emplace (number, std::move (socket), tools, context, number, [this, number]
        {
            asio::post (*context, [this, number] { clients.erase (number); });      // not from inside its own callback
        });
    }

    void run()
    {
        const auto keepRunning = asio::make_work_guard (*context);

        while (! context->stopped())
        {
            try                             { context->run(); }
            catch (const std::exception&)   {}      // a failure for one client is no reason to stop serving the rest
        }
    }
};

Server::Server (ToolHandler& tools) : network (std::make_unique<Network> (tools)) {}
Server::~Server() = default;

Status Server::start (std::string address)
{
    if (network->listener != nullptr) return Error { "already started" };
    if (address.empty()) address = defaultAddress();

    auto listener = LocalListener::open (address, *network->context, [n = network.get()] (LocalSocket socket) { n->add (std::move (socket)); });
    if (! listener) return listener.error();
    network->listener = std::move (*listener);
    network->thread = std::thread ([n = network.get()] { n->run(); });
    return Ok {};
}
}
