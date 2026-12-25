#include "Agent.h"
#include "mcp/protocol/Json.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace spritz::control
{
using session::Permission;

namespace
{
constexpr std::array<std::string_view, 4> permissionNames { "observe", "suggest", "perform", "full" };
}

std::string_view nameOf (Permission p)      { return permissionNames[(std::size_t) p]; }

std::optional<Permission> findPermission (std::string_view name)
{
    for (std::size_t i = 0; i < permissionNames.size(); ++i)
        if (permissionNames[i] == name) return (Permission) i;
    return {};
}

Agents::Agents (Host& h, std::string f, std::optional<session::Permission> e) : host (h), file (std::move (f)), forEveryone (e)
{
    if (file.empty()) return;
    std::stringstream text;
    text << std::ifstream (file).rdbuf();
    const auto json = mcp::parse (text.str());
    if (! json.is_object()) return;

    for (auto& [key, name] : json.items())
        if (const auto p = name.is_string() ? findPermission (name.get<std::string>()) : std::nullopt)
            decided[key] = *p;
}

void Agents::joined (std::uint64_t connection, const mcp::Identity& who)
{
    // Two that call themselves the same would be one in the history, and could undo each other's work.
    auto name = who.name;
    const auto isTaken = [&]
    {
        const auto state = host.state();
        return std::any_of (state->agents.begin(), state->agents.end(), [&] (auto& a) { return a.name == name; });
    };
    for (int i = 2; isTaken(); ++i) name = who.name + "-" + std::to_string (i);

    // With the program, so that a key can't be carried from one that was trusted to another by accident.
    const auto key = who.key.empty() ? std::string() : who.key + " " + who.client;
    const auto found = decided.find (key);
    const auto permission = forEveryone ? *forEveryone : key.empty() || found == decided.end() ? Permission::observe : found->second;

    Entry entry { { host.actor (host.connect (name, who.client, permission)), who.client, host.state()->lastEvent, {}, {} }, key, permission };
    entries.insert_or_assign (connection, std::move (entry));
}

void Agents::left (std::uint64_t connection)
{
    learn();
    const auto found = entries.find (connection);
    if (found == entries.end()) return;
    host.disconnect (found->second.agent.actor.connection);
    entries.erase (found);
}

Agent* Agents::find (std::uint64_t connection)
{
    learn();
    const auto found = entries.find (connection);
    return found == entries.end() ? nullptr : &found->second.agent;
}

void Agents::learn()
{
    const auto state = host.state();
    bool isNew = false;

    for (auto& [connection, entry] : entries)
    {
        const auto id = entry.agent.actor.connection;
        entry.agent.actor = host.actor (id);
        entry.agent.actor.connection = id;
        entry.agent.actor.isPerson = false;

        // What the person gave it. While they play by hand it may do less than that, which isn't to be remembered.
        const auto given = std::find_if (state->agents.begin(), state->agents.end(), [id] (auto& a) { return a.connection == id; });
        if (given == state->agents.end() || given->permission == entry.known) continue;

        entry.known = given->permission;
        if (entry.key.empty()) continue;
        decided[entry.key] = entry.known;
        isNew = true;
    }

    if (isNew) save();
}

void Agents::save() const
{
    if (file.empty()) return;
    namespace fs = std::filesystem;
    mcp::Json json = mcp::Json::object();
    for (auto& [key, permission] : decided) json[key] = nameOf (permission);

    // Replaced as a whole, so that a crash leaves either the old decisions or the new ones.
    std::error_code error;
    const auto draft = file + ".new";
    if (const auto folder = fs::path (file).parent_path(); ! folder.empty()) fs::create_directories (folder, error);
    std::ofstream (draft) << json.dump (1) << '\n';
    fs::permissions (draft, fs::perms::owner_read | fs::perms::owner_write, error);
    fs::rename (draft, file, error);
}
}
