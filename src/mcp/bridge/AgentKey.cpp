#include "AgentKey.h"
#include "mcp/protocol/Protocol.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>

namespace spritz::mcp
{
namespace fs = std::filesystem;

namespace
{
std::string variable (const char* name)
{
    const auto* value = std::getenv (name);
    return value != nullptr ? value : "";
}

std::string randomHex()
{
    std::random_device random;
    std::string result;
    for (int i = 0; i < 32; ++i) result += "0123456789abcdef"[random() & 15];
    return result;
}

std::string read (const fs::path& file)
{
    std::string key;
    std::ifstream (file) >> key;
    return key.size() == 32 ? key : std::string();
}
}

std::string agentKeyFolder()
{
    if (const auto given = variable ("SPRITZ_DJ_AGENT_KEYS"); ! given.empty()) return given;

#ifdef _WIN32
    const auto base = variable ("APPDATA");
    return base.empty() ? "" : (fs::path (base) / "Spritz DJ" / "agents").string();
#elif defined (__APPLE__)
    const auto home = variable ("HOME");
    return home.empty() ? "" : home + "/Library/Application Support/Spritz DJ/agents";
#else
    // Not XDG_CONFIG_HOME: some clients don't pass it on, and the key would change with the client.
    const auto home = variable ("HOME");
    return home.empty() ? "" : home + "/.config/spritz-dj/agents";
#endif
}

std::string agentKey (const std::string& name, const std::string& folder)
{
    if (folder.empty()) return {};

    const auto file = fs::path (folder) / (safeName (name.empty() ? "unnamed" : name) + ".key");
    if (auto key = read (file); ! key.empty()) return key;

    std::error_code error;
    fs::create_directories (folder, error);
    fs::permissions (folder, fs::perms::owner_all, error);
    if (error) return {};

    // Written under another name and then linked, which fails if somebody was faster. So two bridges that
    // start together end up with the same key, and nobody sees half of one.
    const auto key = randomHex();
    auto draft = file;
    draft += "." + key.substr (0, 8);
    std::ofstream (draft) << key << '\n';
    fs::permissions (draft, fs::perms::owner_read | fs::perms::owner_write, error);
    fs::create_hard_link (draft, file, error);
    if (error && ! fs::exists (file)) fs::rename (draft, file, error);
    fs::remove (draft, error);
    return read (file);
}
}
