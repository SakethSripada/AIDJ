#pragma once

#include "ui/controls/Segmented.h"
#include "ui/setup/ActionList.h"
#include "ui/setup/FolderList.h"
#include "ui/setup/Page.h"

namespace spritz::ui
{
/** The agents that are connected now, each with what it may do. */
class ConnectedAgents final : public juce::Component
{
public:
    static constexpr int rowHeight = 40;
    std::function<void (std::uint64_t, session::Permission)> onChange;

    void setAgents (std::vector<session::AgentInfo>);
    int idealHeight() const                     { return (int) agents.size() * rowHeight; }
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    std::vector<session::AgentInfo> agents;
    std::vector<std::unique_ptr<Segmented>> choices;
};

/** Which programs with an AI can play here, and what each may do. */
class AgentsPage final : public SetupPage
{
public:
    explicit AgentsPage (SetupHost&);
    void refresh() override;
    void resized() override;

private:
    struct Content final : juce::Component
    {
        explicit Content (AgentsPage& p) : page (p) {}
        void paint (juce::Graphics&) override;
        AgentsPage& page;
    };

    Content content { *this };
    juce::Viewport view;
    ActionList clients;
    ConnectedAgents connected;
    FolderList folders { "None. Agents can use the library, and no other files" };
    std::vector<ClientInfo> known;
    juce::String connectedNote;
    bool isConnectedWarning = false;
    int connectedY = 0, foldersY = 0;

    void copyCommand (const std::string& id);
};
}
