#include "Clients.h"
#include <algorithm>
#include <juce_core/juce_core.h>

namespace spritz::app
{
namespace fs = std::filesystem;

namespace
{
constexpr const char* serverName = "spritz-dj";

juce::String toJuce (const std::string& s)      { return juce::String::fromUTF8 (s.data(), (int) s.size()); }
fs::path pathOf (const juce::File& f)           { return toPath (f.getFullPathName().toStdString()); }
bool isThere (const fs::path& p)                { std::error_code error; return ! p.empty() && fs::exists (p, error); }
}

Clients::Places Clients::Places::ofThisComputer (fs::path bridge)
{
    using juce::File;
    const auto home = pathOf (File::getSpecialLocation (File::userHomeDirectory));
    Places p { home, {}, {}, std::move (bridge) };

   #if JUCE_MAC
    p.settings = home / "Library" / "Application Support";
   #elif JUCE_WINDOWS
    p.settings = pathOf (File::getSpecialLocation (File::userApplicationDataDirectory));
   #else
    p.settings = home / ".config";
   #endif

    // A program that is started from the Dock doesn't get the PATH of a terminal.
    for (const char* f : { ".local/bin", ".claude/local", ".npm-global/bin", ".bun/bin", ".volta/bin", "bin" }) p.programs.push_back (home / f);
   #if JUCE_WINDOWS
    p.programs.push_back (p.settings / "npm");
   #else
    for (const char* f : { "/opt/homebrew/bin", "/usr/local/bin", "/usr/bin" }) p.programs.push_back (f);
   #endif
    const auto path = juce::SystemStats::getEnvironmentVariable ("PATH", {});
   #if JUCE_WINDOWS
    const auto separator = ";";
   #else
    const auto separator = ":";
   #endif
    for (auto& f : juce::StringArray::fromTokens (path, separator, {})) if (juce::File::isAbsolutePath (f)) p.programs.push_back (toPath (f.toStdString()));
    return p;
}

fs::path Clients::findProgram (const std::string& name) const
{
    for (auto& folder : places.programs)
       #if JUCE_WINDOWS
        for (const char* ending : { ".exe", ".cmd" })
       #else
        for (const char* ending : { "" })
       #endif
            if (const auto file = folder / (name + ending); isThere (file)) return file;
    return {};
}

std::vector<Clients::Client> Clients::all() const
{
    const auto& home = places.home;
    const auto claude = places.settings / "Claude";
    std::vector<Client> list
    {
        { "claude", "Claude Desktop", Format::json, claude / "claude_desktop_config.json", { claude, "/Applications/Claude.app" }, "Quit and open Claude once" },
        { "claude-code", "Claude Code", Format::command, home / ".claude.json", { home / ".claude.json", findProgram ("claude") }, "Sessions that start from now on have it" },
        { "codex", "Codex", Format::toml, home / ".codex" / "config.toml", { home / ".codex", findProgram ("codex") }, "Sessions that start from now on have it" },
        { "gemini", "Gemini CLI", Format::json, home / ".gemini" / "settings.json", { home / ".gemini", findProgram ("gemini") }, "Sessions that start from now on have it" },
        { "lm-studio", "LM Studio", Format::json, home / ".lmstudio" / "mcp.json", { home / ".lmstudio", "/Applications/LM Studio.app" }, "Switch it on in the Program tab there, with a model that has at least 32,000 tokens of context" },
        { "cursor", "Cursor", Format::json, home / ".cursor" / "mcp.json", { home / ".cursor", "/Applications/Cursor.app" }, "Switch it on in Cursor's settings, under MCP" }
    };

   #if JUCE_WINDOWS
    // The version from the Microsoft Store keeps its settings in a folder of its own.
    std::error_code error;
    for (auto& package : fs::directory_iterator (places.settings.parent_path() / "Local" / "Packages", error))
        if (const auto file = package.path() / "LocalCache" / "Roaming" / "Claude"; package.path().filename().string().rfind ("Claude_", 0) == 0 && isThere (file))
        {
            list[0].file = file / "claude_desktop_config.json";
            list[0].traces.push_back (file);
        }
   #endif
    return list;
}

ServerEntry Clients::entryFor (const Client& c) const   { return { toText (places.bridge), { "--as", c.id } }; }

Status Clients::bridgeIsUsable() const
{
    const auto text = toText (places.bridge);
    if (! isThere (places.bridge))                                   return Error { "spritz-dj-mcp is missing from this copy of Spritz DJ" };
    if (std::find (places.bridge.begin(), places.bridge.end(), "AppTranslocation") != places.bridge.end()) return Error { "Move Spritz DJ to the Applications folder first, and open it from there" };
    if (text.rfind ("/Volumes/", 0) == 0)                           return Error { "Copy Spritz DJ to the Applications folder first, and open it from there" };
    return Ok {};
}

std::vector<ui::ClientInfo> Clients::list() const
{
    using State = ui::ClientInfo::State;
    std::vector<ui::ClientInfo> result;
    for (auto& c : all())
    {
        ui::ClientInfo info { c.id, c.name, State::absent, {}, {}, true };
        const auto wanted = entryFor (c);
        const auto text = readFile (c.file);
        const auto found = c.format == Format::toml ? toml::find (text, serverName) : json::find (text, serverName);

        if (std::any_of (c.traces.begin(), c.traces.end(), isThere)) info.state = State::ready;
        if (found) info.state = found->command == wanted.command ? State::connected : State::outdated;
        if (info.state == State::connected) info.note = "Connected. " + c.after;

        if (c.format == Format::toml)           info.command = toml::snippet (serverName, wanted);
        else if (c.format == Format::json)      info.command = json::snippet (serverName, wanted);
        else
        {
            info.command = "claude mcp add --scope user " + std::string (serverName) + " -- \"" + wanted.command + "\" --as " + c.id;
            info.canConnect = ! findProgram ("claude").empty();
            if (! info.canConnect && info.state == State::ready) info.note = "The command claude wasn't found. Copy this one into a terminal";
        }
        result.push_back (std::move (info));
    }
    return result;
}

/** Its settings file is written while it runs, so the change goes through its own command. */
Status Clients::runClaude (const std::vector<std::string>& arguments) const
{
    const auto program = findProgram ("claude");
    if (program.empty()) return Error { "The command claude wasn't found" };

    juce::StringArray line { toJuce (toText (program)) };
    for (auto& a : arguments) line.add (toJuce (a));
    juce::ChildProcess process;
    if (! process.start (line)) return Error { "claude can't be started" };
    if (! process.waitForProcessToFinish (20000))
    {
        process.kill();
        return Error { "claude doesn't answer" };
    }
    const auto said = process.readAllProcessOutput().trim();
    if (process.getExitCode() == 0) return Ok {};
    return Error { "claude says: " + said.upToFirstOccurrenceOf ("\n", false, false).toStdString() };
}

Status Clients::change (const std::string& id, bool isConnected) const
{
    if (isConnected) if (const auto usable = bridgeIsUsable(); ! usable) return usable;

    for (auto& c : all())
    {
        if (c.id != id) continue;
        const auto entry = entryFor (c);
        const auto text = readFile (c.file);
        if (c.format == Format::command)
        {
            // It doesn't replace an entry, so an old one goes first.
            if (json::find (text, serverName))
                if (const auto removed = runClaude ({ "mcp", "remove", "--scope", "user", serverName }); ! removed) return removed;
            if (! isConnected) return Ok {};
            return runClaude ({ "mcp", "add", "--scope", "user", serverName, "--", entry.command, "--as", c.id });
        }

        const auto wanted = isConnected ? std::optional (entry) : std::nullopt;
        const auto next = c.format == Format::toml ? toml::with (text, serverName, wanted) : json::with (text, serverName, wanted);
        if (! next) return next.error();
        return *next == text ? Status (Ok {}) : replaceFile (c.file, *next);
    }
    return Error { "There is no program called " + id };
}

Status Clients::connect (const std::string& id) const       { return change (id, true); }
Status Clients::disconnect (const std::string& id) const    { return change (id, false); }
}
