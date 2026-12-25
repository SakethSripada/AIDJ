#include "MainWindow.h"
#include "Relaunch.h"
#include "ui/theme/LookAndFeel.h"
#include <iostream>

namespace spritz::app
{
class Application final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override        { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override     { return JUCE_APPLICATION_VERSION_STRING; }

    /** Two would fight for the sound card and the library. Somebody who starts it again looks for its window. */
    bool moreThanOneInstanceAllowed() override              { return isDemo(); }
    void anotherInstanceStarted (const juce::String&) override
    {
        if (window == nullptr) return;
        window->setMinimised (false);
        window->toFront (true);
    }

    void initialise (const juce::String&) override
    {
        store = std::make_unique<Store>();
        lookAndFeel = std::make_unique<ui::LookAndFeel>();
        juce::LookAndFeel::setDefaultLookAndFeel (lookAndFeel.get());

        if (! isDemo())
        {
            relaunchAfterCrash();
            auto started = Program::start (*store);
            if (! started) return fail (started.error().message);
            program = std::move (*started);
        }

        window = std::make_unique<MainWindow> (*store, program.get());
        if (program != nullptr) program->connect();
        if (getCommandLineParameterArray().contains ("--settings")) window->showSettings();
    }

    void shutdown() override
    {
        window.reset();
        program.reset();
        if (store != nullptr) store->save();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        lookAndFeel.reset();
    }

    void systemRequestedQuit() override                     { if (window != nullptr) window->quit(); else quit(); }

private:
    std::unique_ptr<Store> store;
    std::unique_ptr<ui::LookAndFeel> lookAndFeel;
    std::unique_ptr<Program> program;
    std::unique_ptr<MainWindow> window;

    /** A window on made-up music, for trying it out and for pictures. */
    static bool isDemo()                                    { return getCommandLineParameterArray().contains ("--demo"); }

    /** Without its library there is nothing that the program could do. */
    void fail (const std::string& why)
    {
        std::cerr << why << '\n';
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("Spritz DJ can't open its library").withMessage (ui::text (why)).withButton ("Quit", 0),
                                      [] (int) { juce::JUCEApplication::quit(); });
    }
};
}

START_JUCE_APPLICATION (spritz::app::Application)
