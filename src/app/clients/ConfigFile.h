#pragma once

#include "base/Result.h"
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

/** The settings files in which programs with an AI list the MCP servers they start. They belong to other
    programs, so an entry of ours is put in or taken out and everything else stays as it was. */
namespace aidj::app
{
struct ServerEntry
{
    std::string command;                        // the full path of aidj-mcp
    std::vector<std::string> arguments;
    bool operator== (const ServerEntry&) const = default;
};

/** {"mcpServers": {"aidj": {"command": ..., "args": [...]}}}, as most of them write it. */
namespace json
{
std::optional<ServerEntry> find (const std::string& text, const std::string& name);
/** The whole file with the entry in it, or without it if there is none to set. Fails rather than lose anything:
    on a file that can't be understood, and on comments, which would be gone. */
Result<std::string> with (const std::string& text, const std::string& name, const std::optional<ServerEntry>&);
/** Only the entry, for copying into a file by hand. */
std::string snippet (const std::string& name, const ServerEntry&);
}

/** [mcp_servers.aidj], as Codex writes it. Only our own table is touched, so comments and order stay. */
namespace toml
{
std::optional<ServerEntry> find (const std::string& text, const std::string& name);
Result<std::string> with (const std::string& text, const std::string& name, const std::optional<ServerEntry>&);
std::string snippet (const std::string& name, const ServerEntry&);
}

std::string readFile (const std::filesystem::path&);        // empty if there is none
/** Replaces it as a whole. What was there before the first change stays beside it, with .before-aidj at the end. */
Status replaceFile (const std::filesystem::path&, const std::string& text);

std::filesystem::path toPath (const std::string& utf8);
std::string toText (const std::filesystem::path&);          // UTF-8
}
