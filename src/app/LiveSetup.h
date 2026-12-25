#pragma once

#include "app/FileDialog.h"
#include "app/Program.h"

namespace spritz::app
{
/** The settings of the running program. */
class LiveSetup final : public ui::SetupHost
{
public:
    explicit LiveSetup (Program&);

    /** Something went wrong, for a line in the window. */
    std::function<void (const std::string&)> onProblem;

    devices::CardStatus card() const override               { return program.card.status(); }
    devices::CardOptions cardOptions() const override       { return program.card.options(); }
    devices::CardSettings cardSettings() const override     { return program.cardSettings(); }
    void setCard (const devices::CardSettings& s) override  { program.setCard (s); }
    std::vector<devices::CardInfo> outputs() const override { return program.card.devices().outputs(); }
    std::vector<devices::CardInfo> inputs() const override  { return program.card.devices().inputs(); }

    int trackCount() const override                         { return program.session->library().size(); }
    ui::ImportState importState (Import) const override;
    void import (Import) override;

    std::vector<ui::ClientInfo> clients() const override;
    void connectClient (const std::string& id) override     { changeClient (id, true); }
    void disconnectClient (const std::string& id) override  { changeClient (id, false); }
    std::string connectionProblem() const override          { return program.connectionProblem(); }
    std::vector<session::AgentInfo> agents() const override { return program.session->state()->agents; }
    void setPermission (std::uint64_t, session::Permission) override;
    std::vector<std::string> openFolders() const override   { return program.session->state()->openFolders; }
    void setOpenFolders (const std::vector<std::string>&) override;
    void chooseFolder (std::function<void (std::string)>) override;

    booth::Settings playing() const override                { return program.store.playing(); }
    void setPlaying (const booth::Settings& s) override     { program.setPlaying (s); }
    void chooseSound (std::function<void (std::string)>) override;
    void saveFile (const std::string& title, const std::string& name, const std::string& kinds, std::function<void (std::string)>) override;

    ui::RecordingChoice recording() const override          { return program.store.recording(); }
    void setRecording (const ui::RecordingChoice& r) override       { program.setRecording (r); }
    std::int64_t bytesFree() const override;

    std::vector<ui::ModelInfo> models() const override      { return program.models.list(); }
    void download (const std::string& id) override          { program.models.download (id); }
    void cancelDownload (const std::string& id) override    { program.models.cancel (id); }
    std::int64_t stemBytes() const override;
    void forgetStems() override;

    std::string version() const override;
    void open (Place) override;

private:
    Program& program;
    FileDialog dialog;

    struct Running { int job = 0, before = 0; };
    std::map<Import, Running> imports;
    std::string foundSerato;

    /** What takes a moment to find out is asked for once in a while, and not in every frame. */
    template <class Value>
    struct Slow { Value value {}; double askedAt = -1.0e9; };
    mutable Slow<std::vector<ui::ClientInfo>> knownClients;
    mutable Slow<std::int64_t> cacheBytes;
    std::map<std::string, std::string> clientProblems;
    mutable ui::Errands errands;

    void begin (Import, const juce::File&);
    void changeClient (const std::string& id, bool isConnected);
};
}
