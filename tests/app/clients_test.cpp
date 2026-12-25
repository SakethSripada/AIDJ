#include "Scratch.h"
#include "app/clients/Clients.h"
#include <catch2/catch_test_macros.hpp>

using namespace spritz;
using State = ui::ClientInfo::State;

namespace
{
/** A home folder with some programs in it. */
struct Home
{
    Home()
    {
        scratch.file ("Spritz DJ/spritz-dj-mcp").create();
        places.home = scratch.path();
        places.settings = scratch.path() / "settings";
        places.programs = { scratch.path() / "bin" };
        places.bridge = scratch.path() / "Spritz DJ" / "spritz-dj-mcp";
    }

    ui::ClientInfo info (const std::string& id) const
    {
        for (auto& c : app::Clients (places).list()) if (c.id == id) return c;
        return {};
    }

    test::Scratch scratch;
    app::Clients::Places places;
};
}

TEST_CASE ("programs are found by their folders", "[clients]")
{
    Home home;
    CHECK (home.info ("claude").state == State::absent);
    home.scratch.file ("settings/Claude").createDirectory();
    home.scratch.file (".gemini").createDirectory();
    CHECK (home.info ("claude").state == State::ready);
    CHECK (home.info ("gemini").state == State::ready);
    CHECK (home.info ("codex").state == State::absent);
}

TEST_CASE ("connecting and disconnecting leaves the settings of a program as they were", "[clients]")
{
    Home home;
    const app::Clients clients (home.places);

    for (const auto& [id, file, before] : { std::tuple { "claude", "settings/Claude/claude_desktop_config.json", "{\n  \"a\": 1,\n  \"mcpServers\": {}\n}\n" },
                                            std::tuple { "gemini", ".gemini/settings.json", "{\n  \"b\": 2,\n  \"mcpServers\": {}\n}\n" },
                                            std::tuple { "codex", ".codex/config.toml", "model = \"x\"\n\n" },
                                            std::tuple { "lm-studio", ".lmstudio/mcp.json", "{\n  \"mcpServers\": {}\n}\n" } })
    {
        INFO (id);
        home.scratch.file (file).create();
        home.scratch.file (file).replaceWithText (before, false, false, "\n");
        REQUIRE (clients.connect (id));
        CHECK (home.info (id).state == State::connected);
        CHECK (home.scratch.file (file).loadFileAsString().contains ("spritz-dj-mcp"));
        REQUIRE (clients.disconnect (id));
        CHECK (home.info (id).state == State::ready);
        CHECK (home.scratch.file (file).loadFileAsString() == before);
    }
}

TEST_CASE ("a program that is connected to another copy of Spritz DJ is told apart", "[clients]")
{
    Home home;
    home.scratch.file (".codex").createDirectory();
    REQUIRE (app::Clients (home.places).connect ("codex"));

    home.scratch.file ("Applications/spritz-dj-mcp").create();
    home.places.bridge = home.scratch.path() / "Applications" / "spritz-dj-mcp";
    CHECK (home.info ("codex").state == State::outdated);
    REQUIRE (app::Clients (home.places).connect ("codex"));
    CHECK (home.info ("codex").state == State::connected);
}

TEST_CASE ("nothing is connected to a place that won't last", "[clients]")
{
    Home home;
    home.scratch.file (".codex").createDirectory();
    home.places.bridge = home.scratch.path() / "missing";
    CHECK_FALSE (app::Clients (home.places).connect ("codex"));
    home.scratch.file ("AppTranslocation/1/spritz-dj-mcp").create();
    home.places.bridge = home.scratch.path() / "AppTranslocation" / "1" / "spritz-dj-mcp";
    CHECK_FALSE (app::Clients (home.places).connect ("codex"));
    CHECK (home.info ("codex").state == State::ready);
}

#if ! JUCE_WINDOWS
TEST_CASE ("Claude Code is asked to change its settings itself", "[clients]")
{
    Home home;
    const auto program = home.scratch.file ("bin/claude");
    program.create();
    CHECK (home.info ("claude-code").canConnect);
    const auto log = home.scratch.file ("log");
    program.replaceWithText ("#!/bin/sh\nfor a in \"$@\"; do printf '%s|' \"$a\" >> '" + log.getFullPathName() + "'; done\n", false, false, "\n");
    program.setExecutePermission (true);
    const auto connected = app::Clients (home.places).connect ("claude-code");
    INFO ((connected ? std::string() : connected.error().message));
    REQUIRE (connected);
    CHECK (log.loadFileAsString().toStdString() == "mcp|add|--scope|user|spritz-dj|--|" + app::toText (home.places.bridge) + "|--as|claude-code|");

    program.replaceWithText ("#!/bin/sh\necho 'no such thing' >&2\nexit 1\n", false, false, "\n");
    program.setExecutePermission (true);
    const auto status = app::Clients (home.places).connect ("claude-code");
    REQUIRE_FALSE (status);
    CHECK (status.error().message == "claude says: no such thing");
}
#endif
