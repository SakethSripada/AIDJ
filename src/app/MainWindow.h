#pragma once

#include "app/LiveSetup.h"
#include "app/QuitCard.h"
#include "app/ToolWindow.h"
#include "ui/setup/AgentCard.h"
#include "ui/setup/SettingsPanel.h"
#include "ui/shell/MainMenu.h"

namespace spritz::app
{
/** What lies in the window: the view, and above it the few things that ask something. */
class Shell final : public juce::Component
{
public:
    Shell (ui::Source&, ui::MainView::Host);

    ui::MainView view;
    ui::AgentCard agentCard;
    std::unique_ptr<QuitCard> quitCard;

    /** Asks whether to quit; asking twice makes no difference. */
    void askToQuit (std::function<void()> quit);
    void stopAsking();
    void setAgentCardVisible (bool);
    void resized() override;
};

/** The main window, on the running program or, without one, on a made-up set. */
class MainWindow final : public juce::DocumentWindow, private juce::MenuBarModel, private juce::Timer
{
public:
    MainWindow (Store&, Program*);
    ~MainWindow() override;

    void closeButtonPressed() override          { quit(); }
    /** At once if nothing plays. Otherwise somebody has to say so, and the music fades. */
    void quit();
    void showSettings (std::optional<ui::SettingsPanel::Tab> = {});
    void say (const std::string&);

    ui::MainView& view()                        { return shell->view; }

    void focusGained (FocusChangeType) override { if (shell != nullptr) shell->view.grabKeyboardFocus(); }
    void activeWindowStatusChanged() override;

private:
    enum Command { settings = 1 };

    Store& store;
    Program* const program;
    std::unique_ptr<ui::Source> demo;
    std::unique_ptr<ui::SetupHost> setup;
    std::unique_ptr<Shell> shell;
    std::unique_ptr<ui::FrameClock::Window> frames;
    std::unique_ptr<ToolWindow> settingsWindow;
    bool isEnding = false;
    std::set<std::uint64_t> answered;           // connections, so that a card goes at once

    std::optional<ui::MainView::Host::Notice> notice();
    void act (ui::MainView::Host::Does);
    void lookAtAgents();
    std::unique_ptr<ui::SetupPage> controllersPage();
    void saveLayout();

    juce::StringArray getMenuBarNames() override                { return ui::menuNames(); }
    juce::PopupMenu getMenuForIndex (int, const juce::String& name) override       { return shell != nullptr ? view().menu (name) : juce::PopupMenu(); }
    void menuItemSelected (int id, int) override                { if (id == settings) showSettings(); }
    void timerCallback() override               { lookAtAgents(); }
};
}
