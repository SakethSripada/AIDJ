#include "platform/MessageThread.h"
#include "ui/demo/DemoSource.h"
#include "ui/shell/MainView.h"
#include "ui/theme/LookAndFeel.h"
#include <iostream>

/** spritz_ui_demo [scene] [width] [height]     the window on a made-up set, to try with a real mouse and keyboard.
    A scene is a number, in the order of DemoSource::Scene. What the booth was asked to do goes to the output. */
int main (int argc, char* argv[])
{
    using namespace spritz::ui;
    const spritz::MessageThread messageThread;
    spritz::ui::LookAndFeel look;
    juce::LookAndFeel::setDefaultLookAndFeel (&look);
    {
        const auto number = [&] (int i, int usual) { return argc > i ? juce::String (argv[i]).getIntValue() : usual; };
        DemoSource source ((DemoSource::Scene) number (1, 0));

        struct Window final : juce::DocumentWindow, juce::Timer
        {
            Window (DemoSource& s, int width, int height) : DocumentWindow ("Spritz DJ demo", color::ground, allButtons), source (s)
            {
                setUsingNativeTitleBar (true);
                auto* view = new MainView (s, {});
                view->setSize (width, height);
                setContentOwned (view, true);
                setTopLeftPosition (0, 0);
                setVisible (true);
                view->grabKeyboardFocus();
                startTimer (100);
            }
            void closeButtonPressed() override      { juce::MessageManager::getInstance()->stopDispatchLoop(); }
            void timerCallback() override           { for (auto& call : source.takeCalls()) std::cout << call << std::endl; }
            DemoSource& source;
        } window (source, number (2, 1440), number (3, 900));

        juce::MessageManager::getInstance()->runDispatchLoop();
    }
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}
