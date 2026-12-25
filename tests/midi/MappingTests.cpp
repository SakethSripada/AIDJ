#include "Fakes.h"
#include "midi/Mappings.h"
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cmath>
#include <filesystem>
#include <fstream>

using namespace spritz;
using namespace spritz::midi;
using namespace spritz::midi::test;
using Catch::Matchers::ContainsSubstring;

namespace
{
std::string wrong (const std::string& control, const std::string& top = "")
{
    const auto m = readMapping ("{ \"name\": \"x\", " + top + "\"controls\": [ " + control + " ] }");
    REQUIRE_FALSE (m);
    return m.error().message;
}
}

TEST_CASE ("Every action can be written and read again")
{
    for (auto& text : allActions())
    {
        INFO (text);
        const auto a = readAction (text);
        REQUIRE (a);
        CHECK (textOf (*a) == text);
    }

    for (const auto* text : { "loop", "loop 1", "loop 1/32", "roll 1/8", "jumpBack 16", "browse -1", "hotCue 8", "syncOnce", "toggle echo", "echo.time" })
    {
        const auto a = readAction (text);
        REQUIRE (a);
        CHECK (textOf (*a) == text);
    }

    // One beat isn't the size that happens to be set.
    CHECK_FALSE (*readAction ("loop 1") == *readAction ("loop"));
    CHECK (readAction ("loop 1")->argument == booth::oneBeat);
}

TEST_CASE ("Errors in a mapping say where and what")
{
    CHECK_THAT (wrong (R"({ "midi": "90 0B", "do": "paly", "deck": "1" })"), ContainsSubstring ("control 1") && ContainsSubstring ("Did you mean \"play\"?"));
    CHECK_THAT (wrong (R"({ "midi": "90 0B", "do": "play" })"), ContainsSubstring ("needs a \"deck\""));
    CHECK_THAT (wrong (R"({ "midi": "90 0B", "do": "play", "dekc": "1" })"), ContainsSubstring ("dekc"));
    CHECK_THAT (wrong (R"({ "midi": "90 0B", "do": "hotCue 9", "deck": "1" })"), ContainsSubstring ("1 to 8"));
    CHECK_THAT (wrong (R"({ "midi": "90 0B", "do": "loop 3", "deck": "1" })"), ContainsSubstring ("size in beats"));
    CHECK_THAT (wrong (R"({ "midi": "90 0B", "do": "low", "deck": "1" })"), ContainsSubstring ("button"));
    CHECK_THAT (wrong (R"({ "midi": "B0 0B", "do": "browse", "as": "position" })"), ContainsSubstring ("ends"));
    CHECK_THAT (wrong (R"({ "midi": "90 0B", "do": "mode loops" })"), ContainsSubstring ("loops"));
    CHECK_THAT (wrong (R"({ "midi": "90 00..07", "do": "hotCue 1..7", "deck": "1" })"), ContainsSubstring ("8 controls"));
    CHECK_THAT (wrong (R"({ "midi": "{n} 0B", "do": "play", "deck": "1" })"), ContainsSubstring ("{n}"));
    CHECK_THAT (wrong (R"({ "midi": "zz", "do": "play", "deck": "1" })"), ContainsSubstring ("zz"));
    CHECK_THAT (wrong (R"({ "do": "play", "deck": "1" })"), ContainsSubstring ("midi"));
    CHECK_THAT (wrong (R"({ "for": [ { "deck": "left" } ], "controls": [ { "midi": "90 01", "do": "nix" } ] })"), ContainsSubstring ("control 1, control 1"));
    CHECK_FALSE (readMapping ("{ not json"));
    CHECK_FALSE (readMapping ("[]"));
    CHECK_FALSE (readMapping (R"({ "name": 5, "controls": [] })"));
    CHECK_FALSE (readMapping (R"({ "name": "x", "controls": [ 5 ] })"));
    CHECK_FALSE (readMapping (R"({ "name": "x", "controls": [ { "midi": "90 01", "do": "sync", "deck": "1", "invert": "yes" } ] })"));
    CHECK_FALSE (readMapping (R"({ "name": "x", "keepAlive": 5, "controls": [] })"));
}

TEST_CASE ("Later lines replace earlier ones")
{
    Rig r (R"({ "name": "x", "controls": [
        { "midi": "90 01", "do": "play", "deck": "1" },
        { "midi": "90 02", "shiftMidi": "90 03", "do": "cue", "shift": "toStart", "deck": "1" },
        { "midi": "90 01", "do": "sync", "deck": "2" },
        { "midi": "90 03", "do": "slip", "deck": "2" } ] })");
    CHECK (r.play ("90 01 7F") == "2 sync");
    CHECK (r.play ("90 03 7F") == "2 slip");
    CHECK (r.play ("90 02 7F") == "1 cue");
}

TEST_CASE ("Changed mappings are kept in a folder, and the originals come back")
{
    namespace fs = std::filesystem;
    const auto folder = fs::temp_directory_path() / fs::path (u8"spritz midi t\u00e4st");
    fs::remove_all (folder);
    const auto name = folder.u8string();
    const std::string utf8 (name.begin(), name.end());

    Mappings m (utf8);
    CHECK (m.problems().empty());
    CHECK (m.find ("PIONEER DDJ-400 MIDI 1").mapping->name == "Pioneer DDJ-400");
    CHECK (m.find ("DDJ-400").mapping->ticksPerTurn == 720);
    CHECK (m.find ("Launchpad Mini MK3 LPMiniMK3 MIDI Out").mapping->name == "Novation Launchpad Mini MK3");
    CHECK (m.find ("Launchpad Mini").mapping->name == "Novation Launchpad and Launchpad Mini");
    CHECK (m.find ("Some new device").mapping->ports.empty());

    auto changed = withControl (m.find ("DDJ-400").json, R"({ "midi": "90 0B", "do": "cue", "deck": "left" })", "DDJ-400");
    REQUIRE (changed);
    REQUIRE (m.save (*changed));
    CHECK (m.find ("DDJ-400").isOwn);

    Mappings again (utf8);
    CHECK (again.find ("DDJ-400").isOwn);
    Rig r (again.find ("DDJ-400").mapping);
    CHECK (r.play ("90 0B 7F") == "1 cue");

    // Learned twice, it is still one line.
    const auto twice = withControl (*changed, R"({ "midi": "90 0B", "do": "sync", "deck": "left" })", "DDJ-400");
    REQUIRE (twice);
    CHECK (std::abs ((int) twice->size() - (int) changed->size()) < 10);

    REQUIRE (again.restore ("Pioneer DDJ-400"));
    CHECK_FALSE (again.find ("DDJ-400").isOwn);

    // A device that nothing is known about gets a mapping of its own.
    const auto own = withControl (again.find ("Box").json, R"({ "midi": "95 01", "do": "play", "deck": "1" })", "Box");
    REQUIRE (own);
    REQUIRE (again.save (*own));
    CHECK (again.find ("Box").mapping->name == "Box");
    CHECK (again.find ("Other").mapping->name == "Generic");

    {
        std::ofstream broken (folder / "broken.json");
        broken << "{ \"name\": \"y\", \"controls\": [ { \"midi\": \"90 0B\", \"do\": \"paly\" } ] }";
    }
    again.reload();
    REQUIRE (again.problems().size() == 1);
    CHECK_THAT (again.problems()[0], ContainsSubstring ("broken.json") && ContainsSubstring ("play"));
    CHECK (again.find ("Box").mapping->name == "Box");
    fs::remove_all (folder);
}
