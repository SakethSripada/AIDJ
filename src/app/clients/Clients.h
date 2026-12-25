#pragma once

#include "app/clients/ConfigFile.h"
#include "ui/setup/SetupHost.h"

namespace spritz::app
{
/** The programs that can be connected with one click, and how each is told about spritz-dj-mcp. */
class Clients
{
public:
    /** Where things are on this computer. Tests make up a home of their own. */
    struct Places
    {
        std::filesystem::path home, settings;           // settings: AppData\Roaming, or Library/Application Support
        std::vector<std::filesystem::path> programs;    // folders in which commands are looked for
        std::filesystem::path bridge;                   // spritz-dj-mcp

        static Places ofThisComputer (std::filesystem::path bridge);
    };

    explicit Clients (Places p) : places (std::move (p)) {}

    /** Reads a few small files. */
    std::vector<ui::ClientInfo> list() const;
    Status connect (const std::string& id) const;
    Status disconnect (const std::string& id) const;

    /** Whether the bridge is where it can stay. macOS runs a program that was just downloaded from a folder
        that is gone when it ends, and disk images are ejected. */
    Status bridgeIsUsable() const;

private:
    enum class Format { json, toml, command };
    struct Client
    {
        std::string id, name;
        Format format = Format::json;
        std::filesystem::path file;                     // its settings
        std::vector<std::filesystem::path> traces;      // one of these exists if it is installed
        std::string after;                              // what a person has to do then
    };

    Places places;

    std::vector<Client> all() const;
    ServerEntry entryFor (const Client&) const;
    std::filesystem::path findProgram (const std::string& name) const;
    Status change (const std::string& id, bool isConnected) const;
    Status runClaude (const std::vector<std::string>& arguments) const;
};
}
