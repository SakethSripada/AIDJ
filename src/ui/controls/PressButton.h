#pragma once

#include "ui/controls/Button.h"

namespace spritz::ui
{
/** A button of a deck. It acts when it is pressed and not when it is let go, and knows how long it
    is held, because the booth has buttons for which that matters, such as CUE. */
class PressButton final : public juce::Component, public HintSource
{
public:
    PressButton (juce::String name, juce::String label, TextStyle = TextStyle::label);

    std::function<void()> onPress, onRelease, onMenu;

    void setLabel (const juce::String&);
    void setIcon (Icon, bool isFilled = false);
    void setLit (bool);                         // on: bone
    void setHint (juce::String h)               { hint = std::move (h); }
    /** Its face is dark until something is on, for rows of buttons that are rarely used. */
    void setQuiet (bool q)                      { isQuiet = q; repaint(); }
    bool isLit() const                          { return lit; }
    const juce::String& getLabel() const        { return label; }

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override      { repaint(); }
    void mouseExit (const juce::MouseEvent&) override       { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void enablementChanged() override                       { repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    juce::String label, hint;
    TextStyle style;
    Icon icon = Icon::none;
    bool isFilled = false, lit = false, isHeld = false, isQuiet = false;
};
}
