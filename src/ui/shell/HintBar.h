#pragma once

#include "ui/support/FrameClock.h"
#include "ui/support/Hint.h"
#include "ui/theme/Text.h"

namespace spritz::ui
{
/** Says what the pointer can do to the thing under it, and how the audio device is doing.

    It watches the mouse over the whole window and asks the component below for its hint, so
    views only have to answer. */
class HintBar final : public juce::Component
{
public:
    explicit HintBar (juce::Component& window);
    ~HintBar() override;

    struct Status { double sampleRate = 0, latencyMs = 0, load = 0; int blockSize = 0; };
    void setStatus (const Status&);
    std::function<void()> onStatusClicked;

    /** Shows a message, such as why something couldn't be done. After long enough to read it,
        it goes when the pointer moves to something else, and later when it moves at all. */
    void say (juce::String message, bool isProblem = true);
    const juce::String& said() const        { return message; }

    /** What can be done with the thing under the pointer. */
    void show (Hint);

    std::function<juce::uint32()> clock = [] { return juce::Time::getMillisecondCounter(); };

    /** Asks again, after a modifier key or what is under the pointer changed. */
    void refresh();

    /** Asks what is at a position in the window, or says nothing if that is outside. */
    void lookAt (juce::Point<int>, juce::ModifierKeys);

    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    /** Hears the mouse in every component of the window. */
    struct Watcher final : juce::MouseListener
    {
        explicit Watcher (HintBar& b) : bar (b) {}

        void mouseMove (const juce::MouseEvent&) override       { bar.refresh(); }
        void mouseEnter (const juce::MouseEvent&) override      { bar.refresh(); }
        void mouseDrag (const juce::MouseEvent& e) override     { bar.showDrag (e); }
        void mouseExit (const juce::MouseEvent& e) override     { bar.lookAt (e.getEventRelativeTo (&bar.window).getPosition(), e.mods); }

        HintBar& bar;
    };

    juce::Component& window;
    Watcher watcher { *this };
    Hint hint;
    juce::String message, status, load;
    juce::uint32 messageTime = 0;
    bool isProblem = false, isLoadHigh = false;

    juce::Rectangle<int> statusArea() const         { return getLocalBounds().removeFromRight (250); }
    void showDrag (const juce::MouseEvent&);
};
}
