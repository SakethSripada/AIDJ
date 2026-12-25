#include "ConfigFile.h"
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

namespace spritz::app
{
namespace fs = std::filesystem;

fs::path toPath (const std::string& s)          { return { std::u8string (s.begin(), s.end()) }; }
std::string toText (const fs::path& p)          { const auto s = p.u8string(); return { s.begin(), s.end() }; }

std::string readFile (const fs::path& file)
{
    std::ifstream in (file, std::ios::binary);
    std::ostringstream text;
    if (in) text << in.rdbuf();
    return text.str();
}

Status replaceFile (const fs::path& given, const std::string& text)
{
    std::error_code error;

    // Some keep their settings in a repository and have a link here. The link stays one.
    auto file = fs::weakly_canonical (given, error);
    if (error) file = given;
    fs::create_directories (file.parent_path(), error);

    auto backup = file, draft = file;
    backup += ".before-spritz-dj";
    draft += ".spritz-new";
    if (fs::exists (file, error) && ! fs::exists (backup, error)) fs::copy_file (file, backup, error);

    {
        std::ofstream out (draft, std::ios::binary | std::ios::trunc);
        out << text;
        out.close();
        if (! out)
        {
            fs::remove (draft, error);
            return Error { toText (file) + " can't be written" };
        }
    }

    if (fs::exists (file, error)) fs::permissions (draft, fs::status (file, error).permissions(), error);
    fs::rename (draft, file, error);
    if (! error) return Ok {};
    const auto why = error.message();
    fs::remove (draft, error);
    return Error { toText (file) + " can't be written: " + why };
}

//==============================================================================
namespace json
{
using Json = nlohmann::ordered_json;            // keeps the order that the file has

namespace
{
constexpr const char* serversKey = "mcpServers";

Json toJson (const ServerEntry& e)              { return { { "command", e.command }, { "args", e.arguments } }; }
}

std::optional<ServerEntry> find (const std::string& text, const std::string& name)
{
    const auto file = Json::parse (text, nullptr, false, true);
    if (! file.is_object() || ! file.contains (serversKey) || ! file[serversKey].is_object()) return {};
    const auto& servers = file[serversKey];
    if (! servers.contains (name) || ! servers[name].is_object()) return {};

    ServerEntry e;
    const auto& entry = servers[name];
    if (entry.contains ("command") && entry["command"].is_string()) e.command = entry["command"].get<std::string>();
    if (entry.contains ("args") && entry["args"].is_array())
        for (auto& a : entry["args"]) if (a.is_string()) e.arguments.push_back (a.get<std::string>());
    return e;
}

Result<std::string> with (const std::string& text, const std::string& name, const std::optional<ServerEntry>& entry)
{
    Json file = Json::object();
    if (text.find_first_not_of (" \t\r\n") != std::string::npos)
    {
        file = Json::parse (text, nullptr, false);
        if (file.is_discarded())
            return Error { Json::accept (text, true) ? "It has comments, which would be lost. Copy the entry into it by hand"
                                                     : "It can't be read. Copy the entry into it by hand" };
        if (! file.is_object() || (file.contains (serversKey) && ! file[serversKey].is_object())) return Error { "It isn't written as expected. Copy the entry into it by hand" };
    }

    if (entry)
    {
        // Settings that a person added to our entry stay.
        auto& mine = file[serversKey][name];
        if (! mine.is_object()) mine = Json::object();
        const auto wanted = toJson (*entry);            // must outlive the loop
        for (auto& [key, value] : wanted.items()) mine[key] = value;
    }
    else if (file.contains (serversKey)) file.at (serversKey).erase (name);

    return file.dump (2) + "\n";
}

std::string snippet (const std::string& name, const ServerEntry& e)
{
    return Json { { serversKey, { { name, toJson (e) } } } }.dump (2) + "\n";
}
}

//==============================================================================
namespace toml
{
namespace
{
std::string trimmed (std::string_view s)
{
    const auto from = s.find_first_not_of (" \t\r"), to = s.find_last_not_of (" \t\r");
    return from == std::string_view::npos ? std::string() : std::string (s.substr (from, to - from + 1));
}

/** JSON's strings are strings of TOML too. */
std::string quoted (const std::string& s)       { return nlohmann::json (s).dump(); }

/** From the header of our table to that of the next one that isn't part of ours. */
struct Range { std::size_t from = std::string::npos, to = 0; };

Range tableOf (const std::string& text, const std::string& name)
{
    const auto header = "[mcp_servers." + name;
    Range range;
    for (std::size_t at = 0; at < text.size();)
    {
        const auto end = std::min (text.find ('\n', at), text.size());
        const auto line = trimmed (std::string_view (text).substr (at, end - at));
        const bool isHeader = ! line.empty() && line[0] == '[';
        const bool isOurs = isHeader && line.rfind (header, 0) == 0 && line.size() > header.size() && (line[header.size()] == ']' || line[header.size()] == '.');

        if (isOurs && range.from == std::string::npos) range.from = at;
        if (isHeader && ! isOurs && range.from != std::string::npos) { range.to = at; return range; }
        at = end + 1;
    }
    range.to = text.size();
    return range;
}

/** The value of a line "key = value", read as JSON, which strings and lists in double quotes are; TOML's single
    quotes, in which nothing is escaped, are turned into them first. */
nlohmann::json valueOf (const std::string& line)
{
    std::string value;
    bool isInDouble = false;
    for (std::size_t i = line.find ('=') + 1; i < line.size(); ++i)
    {
        if (line[i] == '\'' && ! isInDouble)
        {
            const auto end = line.find ('\'', i + 1);
            if (end == std::string::npos) break;
            value += quoted (line.substr (i + 1, end - i - 1));
            i = end;
            continue;
        }
        if (line[i] == '"' && (i == 0 || line[i - 1] != '\\')) isInDouble = ! isInDouble;
        if (line[i] == '#' && ! isInDouble) break;
        value += line[i];
    }
    return nlohmann::json::parse (value, nullptr, false);
}
}

std::string snippet (const std::string& name, const ServerEntry& e)
{
    std::string text = "[mcp_servers." + name + "]\ncommand = " + quoted (e.command) + "\nargs = [";
    for (std::size_t i = 0; i < e.arguments.size(); ++i) text += (i > 0 ? ", " : "") + quoted (e.arguments[i]);
    return text + "]\n";
}

std::optional<ServerEntry> find (const std::string& text, const std::string& name)
{
    const auto range = tableOf (text, name);
    if (range.from == std::string::npos) return {};

    ServerEntry e;
    std::istringstream lines (text.substr (range.from, range.to - range.from));
    std::string line;
    std::getline (lines, line);
    while (std::getline (lines, line))
    {
        const auto t = trimmed (line);
        if (! t.empty() && t[0] == '[') break;          // a table inside ours
        const auto key = trimmed (t.substr (0, std::min (t.find ('='), t.size())));
        if (t.find ('=') == std::string::npos) continue;
        const auto value = valueOf (t);
        if (key == "command" && value.is_string()) e.command = value.get<std::string>();
        if (key == "args" && value.is_array()) for (auto& a : value) if (a.is_string()) e.arguments.push_back (a.get<std::string>());
    }
    return e;
}

Result<std::string> with (const std::string& text, const std::string& name, const std::optional<ServerEntry>& entry)
{
    // The same server could be written in ways that aren't looked for here, and twice is an error in TOML.
    const auto range = tableOf (text, name);
    if (range.from == std::string::npos && (text.find ("mcp_servers = ") != std::string::npos || text.find ("[mcp_servers.\"" + name + "\"]") != std::string::npos))
        return Error { "It isn't written as expected. Copy the entry into it by hand" };

    auto before = range.from == std::string::npos ? text : text.substr (0, range.from);
    auto after = range.from == std::string::npos ? std::string() : text.substr (range.to);
    if (! entry) return before + after;

    if (range.from == std::string::npos && ! before.empty())
    {
        if (before.back() != '\n') before += '\n';
        if (! before.ends_with ("\n\n")) before += '\n';
    }
    return before + snippet (name, *entry) + (after.empty() ? "" : "\n") + after;
}
}
}
