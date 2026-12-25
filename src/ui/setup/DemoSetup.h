#pragma once

#include "ui/setup/SetupHost.h"
#include <map>

namespace spritz::ui
{
/** Settings of a made-up computer, for pictures, tests and the program without any devices. Everything can be
    changed from outside, and every call is noted. */
class DemoSetup final : public SetupHost
{
public:
    DemoSetup();

    devices::CardStatus status;
    devices::CardOptions options;
    devices::CardSettings settings;
    std::vector<devices::CardInfo> cards, microphones;
    std::map<Import, ImportState> imports;
    std::vector<ClientInfo> programs;
    std::vector<session::AgentInfo> connected;
    std::vector<ModelInfo> modelList;
    std::vector<std::string> folders;
    RecordingChoice recordings { "/Users/mira/Music/Spritz DJ Recordings", false, false };
    std::string problem;
    booth::Settings player;
    int tracks = 214;
    std::int64_t stems = 3'400'000'000;
    std::vector<std::string> takeCalls()        { return std::exchange (calls, {}); }

    devices::CardStatus card() const override               { return status; }
    devices::CardOptions cardOptions() const override       { return options; }
    devices::CardSettings cardSettings() const override     { return settings; }
    void setCard (const devices::CardSettings&) override;
    std::vector<devices::CardInfo> outputs() const override { return cards; }
    std::vector<devices::CardInfo> inputs() const override  { return microphones; }
    int trackCount() const override                         { return tracks; }
    ImportState importState (Import) const override;
    void import (Import i) override                         { calls.push_back ("import " + std::to_string ((int) i)); }
    std::vector<ClientInfo> clients() const override        { return programs; }
    void connectClient (const std::string&) override;
    void disconnectClient (const std::string&) override;
    std::string connectionProblem() const override          { return problem; }
    std::vector<session::AgentInfo> agents() const override { return connected; }
    void setPermission (std::uint64_t, session::Permission) override;
    std::vector<std::string> openFolders() const override   { return folders; }
    void setOpenFolders (const std::vector<std::string>& f) override        { folders = f; }
    void chooseFolder (std::function<void (std::string)> chosen) override   { chosen ("/Users/mira/Music/Promos"); }
    booth::Settings playing() const override                { return player; }
    void setPlaying (const booth::Settings& s) override     { player = s; }
    void chooseSound (std::function<void (std::string)> chosen) override    { chosen ("/Users/mira/Music/Samples/Vox.wav"); }
    void saveFile (const std::string&, const std::string& name, const std::string&, std::function<void (std::string)> chosen) override    { chosen ("/Users/mira/Music/" + name); }
    RecordingChoice recording() const override              { return recordings; }
    void setRecording (const RecordingChoice& r) override   { recordings = r; }
    std::int64_t bytesFree() const override                 { return 182'000'000'000; }
    std::vector<ModelInfo> models() const override          { return modelList; }
    void download (const std::string& id) override;
    void cancelDownload (const std::string& id) override;
    std::int64_t stemBytes() const override                 { return stems; }
    void forgetStems() override                             { stems = 0; }
    std::string version() const override                    { return "0.1.0"; }
    void open (Place p) override                            { calls.push_back ("open " + std::to_string ((int) p)); }

private:
    std::vector<std::string> calls;
};
}
