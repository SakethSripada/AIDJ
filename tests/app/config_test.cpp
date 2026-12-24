#include "Scratch.h"
#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

using namespace aidj;
using namespace aidj::app;

namespace
{
const ServerEntry entry { "/Applications/AIDJ.app/Contents/MacOS/aidj-mcp", { "--as", "claude" } };
}

TEST_CASE ("an entry is added to settings without changing anything else", "[config]")
{
    const std::string before = R"({
  "theme": "dark",
  "mcpServers": { "files": { "command": "npx", "args": ["-y", "files"], "env": { "A": "1" } } },
  "a": [1, 2.5, null]
})";
    const auto after = json::with (before, "aidj", entry);
    REQUIRE (after);
    CHECK (json::find (*after, "aidj") == entry);

    auto parsed = nlohmann::ordered_json::parse (*after);
    parsed["mcpServers"].erase ("aidj");
    CHECK (parsed.dump() == nlohmann::ordered_json::parse (before).dump());         // the order as well

    const auto removed = json::with (*after, "aidj", std::nullopt);
    REQUIRE (removed);
    CHECK (nlohmann::ordered_json::parse (*removed) == nlohmann::ordered_json::parse (before));
}

TEST_CASE ("settings that don't exist yet are made", "[config]")
{
    for (const char* empty : { "", "  \n", "{}" })
    {
        const auto made = json::with (empty, "aidj", entry);
        REQUIRE (made);
        CHECK (json::find (*made, "aidj") == entry);
    }
}

TEST_CASE ("settings are left alone if something in them would be lost", "[config]")
{
    CHECK_FALSE (json::with ("{ // mine\n \"a\": 1 }", "aidj", entry));
    CHECK_FALSE (json::with ("{ \"a\": 1 ", "aidj", entry));
    CHECK_FALSE (json::with ("[]", "aidj", entry));
    CHECK_FALSE (json::with ("{ \"mcpServers\": [] }", "aidj", entry));
    CHECK_FALSE (json::find ("{ \"mcpServers\": { \"aidj\": 3 } }", "aidj"));
}

TEST_CASE ("what a person added to our entry stays when its path changes", "[config]")
{
    const auto after = json::with (R"({"mcpServers":{"aidj":{"command":"/old/aidj-mcp","args":[],"env":{"X":"1"}}}})", "aidj", entry);
    REQUIRE (after);
    const auto parsed = nlohmann::json::parse (*after);
    CHECK (parsed["mcpServers"]["aidj"]["env"]["X"] == "1");
    CHECK (parsed["mcpServers"]["aidj"]["command"] == entry.command);
}

TEST_CASE ("a table in TOML is replaced where it stands", "[config]")
{
    const std::string before = "# my settings\nmodel = \"o9\"\n\n[mcp_servers.aidj]\ncommand = '/old/aidj-mcp' # moved\nargs = [\"--as\", 'x']\n\n[mcp_servers.aidj.env]\nA = \"1\"\n\n[mcp_servers.aidjoint]\ncommand = \"other\"\n";
    const auto old = toml::find (before, "aidj");
    REQUIRE (old);
    CHECK (old->command == "/old/aidj-mcp");
    CHECK (old->arguments == std::vector<std::string> { "--as", "x" });

    const auto after = toml::with (before, "aidj", entry);
    REQUIRE (after);
    CHECK (toml::find (*after, "aidj") == entry);
    CHECK (after->starts_with ("# my settings\nmodel = \"o9\"\n"));
    CHECK (toml::find (*after, "aidjoint")->command == "other");

    const auto removed = toml::with (*after, "aidj", std::nullopt);
    REQUIRE (removed);
    CHECK_FALSE (toml::find (*removed, "aidj"));
    CHECK (toml::find (*removed, "aidjoint")->command == "other");
}

TEST_CASE ("a table in TOML is added at the end", "[config]")
{
    const auto added = toml::with ("model = \"o9\"", "aidj", entry);
    REQUIRE (added);
    CHECK (added->starts_with ("model = \"o9\"\n\n[mcp_servers.aidj]\n"));
    CHECK (toml::find (*added, "aidj") == entry);

    // Backslashes of Windows survive being written and read.
    const ServerEntry windows { "C:\\Program Files\\AIDJ\\aidj-mcp.exe", { "--as", "codex" } };
    CHECK (toml::find (*toml::with ("", "aidj", windows), "aidj") == windows);
}

TEST_CASE ("a settings file is replaced as a whole and its first state is kept", "[config]")
{
    const test::Scratch scratch;
    const auto file = scratch.path() / "deep" / "settings.json";
    REQUIRE (replaceFile (file, "one"));
    CHECK (readFile (file) == "one");
    REQUIRE (replaceFile (file, "two"));
    REQUIRE (replaceFile (file, "three"));
    CHECK (readFile (file) == "three");
    CHECK (readFile (file.parent_path() / "settings.json.before-aidj") == "one");
    CHECK (scratch.file ("deep").getNumberOfChildFiles (juce::File::findFiles) == 2);
}
