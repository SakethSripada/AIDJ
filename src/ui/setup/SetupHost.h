#pragma once

#include "devices/CardSettings.h"
#include "session/Session.h"
#include <functional>
#include <string>
#include <vector>

namespace spritz::ui
{
/** A program with an AI in it that can be told to start spritz-dj-mcp. */
struct ClientInfo
{
    enum class State
    {
        absent,                                 // isn't on this computer, as far as can be seen
        ready,                                  // could be connected
        connected,                              // is set up to start this copy of Spritz DJ's bridge
        outdated                                // is set up for a copy in another place
    };

    std::string id, name;
    State state = State::absent;
    std::string note;                           // a problem, or what to do next
    std::string command;                        // to do it by hand: a line for a terminal, or lines for a file
    bool canConnect = true;                     // false: only by hand
};

/** Something to download that the program can do without. */
struct ModelInfo
{
    enum class State { absent, downloading, checking, ready, failed };

    std::string id, name, what;                 // what: it is good for
    std::int64_t bytes = 0;
    State state = State::absent;
    float progress = 0;
    std::string problem;
};

/** One row of the list of imports: a source of music and what became of it. */
struct ImportState
{
    std::string note;                           // "Found in Music/_Serato_", "Added 214 tracks and 12 crates"
    bool isRunning = false, isProblem = false;
    float progress = 0;
};

struct RecordingChoice
{
    std::string folder;
    bool isFlac = false, startsWithSet = false;
    bool operator== (const RecordingChoice&) const = default;
};

/** What the settings show and change. The program implements it on what is running, and a stand-in makes it up
    for pictures and tests. Message thread; nothing here waits. */
class SetupHost
{
public:
    virtual ~SetupHost() = default;

    // Sound -----------------------------------------------------------------------------------------
    virtual devices::CardStatus card() const = 0;
    virtual devices::CardOptions cardOptions() const = 0;
    virtual devices::CardSettings cardSettings() const = 0;
    virtual void setCard (const devices::CardSettings&) = 0;
    virtual std::vector<devices::CardInfo> outputs() const = 0;
    virtual std::vector<devices::CardInfo> inputs() const = 0;

    // Music -----------------------------------------------------------------------------------------
    enum class Import { folder, rekordbox, serato, playlist };
    virtual int trackCount() const = 0;
    virtual ImportState importState (Import) const = 0;
    virtual void import (Import) = 0;           // asks for the file or folder if it isn't known

    // Agents ----------------------------------------------------------------------------------------
    virtual std::vector<ClientInfo> clients() const = 0;
    virtual void connectClient (const std::string& id) = 0;
    virtual void disconnectClient (const std::string& id) = 0;
    virtual std::string connectionProblem() const = 0;      // why no agent can reach the program, or empty
    virtual std::vector<session::AgentInfo> agents() const = 0;
    virtual void setPermission (std::uint64_t connection, session::Permission) = 0;
    virtual std::vector<std::string> openFolders() const = 0;
    virtual void setOpenFolders (const std::vector<std::string>&) = 0;
    virtual void chooseFolder (std::function<void (std::string)> chosen) = 0;

    // Playing ---------------------------------------------------------------------------------------
    virtual booth::Settings playing() const = 0;
    virtual void setPlaying (const booth::Settings&) = 0;

    // Files -----------------------------------------------------------------------------------------
    virtual void chooseSound (std::function<void (std::string)> chosen) = 0;
    virtual void saveFile (const std::string& title, const std::string& name, const std::string& kinds, std::function<void (std::string)> chosen) = 0;

    // Recording -------------------------------------------------------------------------------------
    virtual RecordingChoice recording() const = 0;
    virtual void setRecording (const RecordingChoice&) = 0;
    virtual std::int64_t bytesFree() const = 0;             // where recordings go; -1 if unknown

    // Stems -----------------------------------------------------------------------------------------
    virtual std::vector<ModelInfo> models() const = 0;
    virtual void download (const std::string& id) = 0;
    virtual void cancelDownload (const std::string& id) = 0;
    virtual std::int64_t stemBytes() const = 0;             // of the stems that are kept on disk
    virtual void forgetStems() = 0;

    // About -----------------------------------------------------------------------------------------
    virtual std::string version() const = 0;
    enum class Place { source, license, credits, files, recordings, manual, agentGuide, problems };
    virtual void open (Place) = 0;
};
}
