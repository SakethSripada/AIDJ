#include "Scratch.h"
#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

using namespace spritz;
using namespace spritz::app;

namespace
{
const ServerEntry entry { "/Applications/Spritz DJ.app/Contents/MacOS/spritz-dj-mcp", { "--as", "claude" } };
}

TEST_CASE ("an entry is added to settings without changing anything else", "[config]")
{
    const std::string before = R"({
  "theme": "dark",
  "mcpServers": { "files": { "command": "npx", "args": ["-y", "files"], "env": { "A": "1" } } },
  "a": [1, 2.5, null]
})";
    const auto after = json::with (before, "spritz-dj", entry);
    REQUIRE (after);
    CHECK (json::find (*after, "spritz-dj") == entry);

    auto parsed = nlohmann::ordered_json::parse (*after);
    parsed["mcpServers"].erase ("spritz-dj");
    CHECK (parsed.dump() == nlohmann::ordered_json::parse (before).dump());         // the order as well

    const auto removed = json::with (*after, "spritz-dj", std::nullopt);
    REQUIRE (removed);
    CHECK (nlohmann::ordered_json::parse (*removed) == nlohmann::ordered_json::parse (before));
}

TEST_CASE ("settings that don't exist yet are made", "[config]")
{
    for (const char* empty : { "", "  \n", "{}" })
    {
        const auto made = json::with (empty, "spritz-dj", entry);
        REQUIRE (made);
        CHECK (json::find (*made, "spritz-dj") == entry);
    }
}

TEST_CASE ("settings are left alone if something in them would be lost", "[config]")
{
    CHECK_FALSE (json::with ("{ // mine\n \"a\": 1 }", "spritz-dj", entry));
    CHECK_FALSE (json::with ("{ \"a\": 1 ", "spritz-dj", entry));
    CHECK_FALSE (json::with ("[]", "spritz-dj", entry));
    CHECK_FALSE (json::with ("{ \"mcpServers\": [] }", "spritz-dj", entry));
    CHECK_FALSE (json::find ("{ \"mcpServers\": { \"spritz-dj\": 3 } }", "spritz-dj"));
}

TEST_CASE ("what a person added to our entry stays when its path changes", "[config]")
{
    const auto after = json::with (R"({"mcpServers":{"spritz-dj":{"command":"/old/spritz-dj-mcp","args":[],"env":{"X":"1"}}}})", "spritz-dj", entry);
    REQUIRE (after);
    const auto parsed = nlohmann::json::parse (*after);
    CHECK (parsed["mcpServers"]["spritz-dj"]["env"]["X"] == "1");
    CHECK (parsed["mcpServers"]["spritz-dj"]["command"] == entry.command);
}

TEST_CASE ("a table in TOML is replaced where it stands", "[config]")
{
    const std::string before = "# my settings\nmodel = \"o9\"\n\n[mcp_servers.spritz-dj]\ncommand = '/old/spritz-dj-mcp' # moved\nargs = [\"--as\", 'x']\n\n[mcp_servers.spritz-dj.env]\nA = \"1\"\n\n[mcp_servers.spritzoint]\ncommand = \"other\"\n";
    const auto old = toml::find (before, "spritz-dj");
    REQUIRE (old);
    CHECK (old->command == "/old/spritz-dj-mcp");
    CHECK (old->arguments == std::vector<std::string> { "--as", "x" });

    const auto after = toml::with (before, "spritz-dj", entry);
    REQUIRE (after);
    CHECK (toml::find (*after, "spritz-dj") == entry);
    CHECK (after->starts_with ("# my settings\nmodel = \"o9\"\n"));
    CHECK (toml::find (*after, "spritzoint")->command == "other");

    const auto removed = toml::with (*after, "spritz-dj", std::nullopt);
    REQUIRE (removed);
    CHECK_FALSE (toml::find (*removed, "spritz-dj"));
    CHECK (toml::find (*removed, "spritzoint")->command == "other");
}

TEST_CASE ("a table in TOML is added at the end", "[config]")
{
    const auto added = toml::with ("model = \"o9\"", "spritz-dj", entry);
    REQUIRE (added);
    CHECK (added->starts_with ("model = \"o9\"\n\n[mcp_servers.spritz-dj]\n"));
    CHECK (toml::find (*added, "spritz-dj") == entry);

    // Backslashes of Windows survive being written and read.
    const ServerEntry windows { "C:\\Program Files\\Spritz DJ\\spritz-dj-mcp.exe", { "--as", "codex" } };
    CHECK (toml::find (*toml::with ("", "spritz-dj", windows), "spritz-dj") == windows);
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
    CHECK (readFile (file.parent_path() / "settings.json.before-spritz-dj") == "one");
    CHECK (scratch.file ("deep").getNumberOfChildFiles (juce::File::findFiles) == 2);
}
