#include "MainWindow.h"
#include "app/Notices.h"
#include "app/TitleBar.h"
#include "ui/demo/DemoSource.h"
#include "ui/setup/ControllersPage.h"
#include "ui/setup/DemoSetup.h"
#include "ui/support/Motion.h"

namespace spritz::app
{
Shell::Shell (ui::Source& source, ui::MainView::Host host) : view (source, std::move (host))
{
    addAndMakeVisible (view);
    addChildComponent (agentCard);
}

void Shell::resized()
{
    view.setBounds (getLocalBounds());
    agentCard.setTopRightPosition (getWidth() - ui::size::gutter - ui::size::inset, ui::size::topBar + ui::size::inset);
    if (quitCard != nullptr) quitCard->setBounds (getLocalBounds());
}

void Shell::askToQuit (std::function<void()> quit)
{
    if (quitCard != nullptr) return;
    quitCard = std::make_unique<QuitCard>();

    // Later, because the card is gone after either answer.
    const auto answer = [this] (std::function<void()> then)
    {
        juce::MessageManager::callAsync ([shell = SafePointer (this), then = std::move (then)]
        {
            if (shell == nullptr) return;
            shell->stopAsking();
            if (then) then();
        });
    };
    quitCard->onStay = [answer] { answer ({}); };
    quitCard->onQuit = [answer, quit = std::move (quit)] { answer (quit); };
    addAndMakeVisible (*quitCard);
    resized();
    quitCard->grabKeyboardFocus();
}

void Shell::stopAsking()
{
    quitCard.reset();
    view.grabKeyboardFocus();
}

void Shell::setAgentCardVisible (bool shouldShow)
{
    if (agentCard.isVisible() != shouldShow) agentCard.setVisible (shouldShow);
}

//==============================================================================
MainWindow::MainWindow (Store& s, Program* p)
    : DocumentWindow ("Spritz DJ", ui::color::ground, DocumentWindow::allButtons), store (s), program (p)
{
    if (program != nullptr)
    {
        auto live = std::make_unique<LiveSetup> (*program);
        live->onProblem = [this] (const std::string& text) { say (text); };
        setup = std::move (live);
        program->source.onProblem = [this] (const std::string& text) { say (text); };
    }
    else
    {
        demo = std::make_unique<ui::DemoSource>();
        setup = std::make_unique<ui::DemoSetup>();
    }

    ui::MainView::Host host;
    host.openSettings = [this] { showSettings(); };
    host.chooseFolder = [this] { setup->import (ui::SetupHost::Import::folder); };
    host.act = [this] (auto what) { act (what); };
    host.chooseSound = [this] (auto chosen) { setup->chooseSound (std::move (chosen)); };
    host.saveFile = [this] (auto& title, auto& name, auto& kinds, auto chosen) { setup->saveFile (title.toStdString(), name.toStdString(), kinds.toStdString(), std::move (chosen)); };
    host.notice = [this] { return notice(); };
    shell = std::make_unique<Shell> (program != nullptr ? static_cast<ui::Source&> (program->source) : *demo, std::move (host));
    shell->agentCard.onAnswer = [this] (std::uint64_t connection, session::Permission permission)
    {
        answered.insert (connection);
        setup->setPermission (connection, permission);
        lookAtAgents();
    };

    setUsingNativeTitleBar (true);
    setResizable (true, false);
    shell->setSize (ui::WindowLayout::minWidth, ui::WindowLayout::minHeight);
    setContentNonOwned (shell.get(), true);
    setResizeLimits (ui::WindowLayout::minWidth, ui::WindowLayout::minHeight, 16000, 16000);

    // A place from last time may be on a display that is gone; JUCE moves the window back then.
    const auto layout = store.layout();
    if (layout.window.isEmpty() || ! restoreWindowStateFromString (layout.window))
    {
        const auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        const auto screen = display != nullptr ? display->userBounds.getSmallestIntegerContainer() : juce::Rectangle<int> (1440, 900);
        centreWithSize (juce::jlimit (ui::WindowLayout::minWidth, 1920, screen.getWidth()), juce::jlimit (ui::WindowLayout::minHeight, 1200, screen.getHeight() - 30));
    }
    view().restoreLook (layout.look);
    view().setFourDecks (layout.hasFourDecks);
    view().setLibraryBig (layout.isLibraryBig);

    if (program != nullptr)
        program->setWindow ({ [this] (int deck) { const auto& table = view().library().table(); if (const auto chosen = table.selected(); ! chosen.empty()) view().loadTo (deck, chosen.front()); },
                              [this] (int rows) { view().library().table().moveSelection (rows, false); },
                              [this] (int steps) { view().library().crates().step (steps); },
                              [this] { const auto chosen = view().library().table().selected(); if (! chosen.empty()) view().loadFree (chosen.front()); } });

    frames = std::make_unique<ui::FrameClock::Window> (*this);
   #if JUCE_MAC
    juce::PopupMenu apple;
    apple.addItem (settings, "Settings...");
    juce::MenuBarModel::setMacMainMenu (this, &apple);
   #endif
    setVisible (true);
    matchTitleBar (*this, ui::color::grouped);
    view().grabKeyboardFocus();
    startTimerHz (4);
}

MainWindow::~MainWindow()
{
    stopTimer();
    saveLayout();
   #if JUCE_MAC
    juce::MenuBarModel::setMacMainMenu (nullptr);
   #endif
    if (program != nullptr)
    {
        program->setWindow ({});
        program->source.onProblem = {};
    }
    settingsWindow.reset();
    frames.reset();
    clearContentComponent();
    shell.reset();
}

void MainWindow::activeWindowStatusChanged()
{
    DocumentWindow::activeWindowStatusChanged();
    ui::motion::apply (ui::motion::Setting::system);        // it may have changed while another program was in front
}

void MainWindow::say (const std::string& text)  { if (shell != nullptr) view().say (ui::text (text)); }

void MainWindow::saveLayout()
{
    store.setLayout ({ getWindowStateAsString(), view().saveLook(), view().hasFourDecks(), view().isLibraryBig() });
    store.save();
}

//==============================================================================
void MainWindow::quit()
{
    if (isEnding) return;
    const auto end = [this]
    {
        isEnding = true;
        saveLayout();
        if (program == nullptr) return juce::JUCEApplication::quit();
        program->fadeOut ([] { juce::JUCEApplication::quit(); });
    };

    if (program == nullptr || (! program->isPlaying() && ! program->session->state()->isRecording)) return end();
    toFront (true);
    shell->askToQuit (end);
}

std::unique_ptr<ui::SetupPage> MainWindow::controllersPage()
{
    if (program == nullptr) return {};
    ui::ControllersPage::Ports ports { midi::Ports::now, [this] { return program->ports() != nullptr ? program->ports()->problems() : std::vector<std::string>(); } };
    return std::make_unique<ui::ControllersPage> (*setup, program->controllers(), std::move (ports));
}

void MainWindow::showSettings (std::optional<ui::SettingsPanel::Tab> tab)
{
    if (settingsWindow == nullptr)
        settingsWindow = std::make_unique<ToolWindow> ("Settings", std::make_unique<ui::SettingsPanel> (*setup, controllersPage()), this, [this] { settingsWindow.reset(); });
    if (tab) static_cast<ui::SettingsPanel*> (settingsWindow->getContentComponent())->show (*tab);
    settingsWindow->toFront (true);
}

std::optional<ui::MainView::Host::Notice> MainWindow::notice()
{
    if (program == nullptr) return {};

    Situation now;
    now.card = program->card.status();
    if (now.card.state == devices::CardStatus::State::lost)
        for (auto& c : program->card.devices().outputs()) if (c.isUsual && c.driver == now.card.driver) now.usualCard = c.name;
    now.isInterrupted = program->isInterrupted();
    if (now.isInterrupted)
        if (const auto state = program->session->state(); ! state->plan->items.empty())
            if (const auto track = program->source.track (state->plan->items.front().track)) now.track = track->title;

    const auto said = noticeFor (now);
    if (said.text.empty()) return {};

    ui::MainView::Host::Notice shown { ui::text (said.text), {} };
    for (auto& c : said.choices)
    {
        shown.choices.push_back ({ ui::text (c.name), [this, does = c.does, usual = now.usualCard]
        {
            switch (does)
            {
                case Notice::Does::goOn:            return program->goOn();
                case Notice::Does::endSet:          return program->endSet();
                case Notice::Does::openSettings:    return showSettings (ui::SettingsPanel::Tab::audio);
                case Notice::Does::useUsualCard:
                {
                    // Only for now. The one that was chosen is taken again when it is back and the program starts.
                    auto other = program->cardSettings();
                    other.output = usual;
                    other.headphones.clear();
                    other.master = 0;
                    (void) program->card.open (other);
                    return program->card.resume();
                }
            }
        } });
    }
    return shown;
}

//==============================================================================
void MainWindow::lookAtAgents()
{
    if (program == nullptr) return;
    for (auto& a : setup->agents())
    {
        if (a.permission != session::Permission::observe || answered.count (a.connection) > 0 || store.wasAsked (a)) continue;
        if (shell->agentCard.connection() != a.connection || ! shell->agentCard.isVisible()) shell->agentCard.show (a);
        return shell->setAgentCardVisible (true);
    }
    shell->setAgentCardVisible (false);
}

void MainWindow::act (ui::MainView::Host::Does what)
{
    using Does = ui::MainView::Host::Does;
    using Import = ui::SetupHost::Import;
    using Place = ui::SetupHost::Place;
    using Tab = ui::SettingsPanel::Tab;
    switch (what)
    {
        case Does::addMusic:            return setup->import (Import::folder);
        case Does::importRekordbox:     return setup->import (Import::rekordbox);
        case Does::importSerato:        return setup->import (Import::serato);
        case Does::importPlaylist:      return setup->import (Import::playlist);
        case Does::showRecordings:      return setup->open (Place::recordings);
        case Does::settings:            return showSettings();
        case Does::keys:                return showSettings (Tab::keys);
        case Does::about:               return showSettings (Tab::about);
        case Does::manual:              return setup->open (Place::manual);
        case Does::agentGuide:          return setup->open (Place::agentGuide);
        case Does::report:              return setup->open (Place::problems);
        case Does::sourceCode:          return setup->open (Place::source);
        case Does::quit:                return quit();
    }
}
}
