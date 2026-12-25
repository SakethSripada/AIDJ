#pragma once

#include "ui/controls/Button.h"

namespace spritz::app
{
/** Asks once before music that people hear stops. Return and Escape both let it play. */
class QuitCard final : public juce::Component
{
public:
    QuitCard();

    std::function<void()> onQuit, onStay;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override   {}      // nothing behind it is reached
    bool keyPressed (const juce::KeyPress&) override;
    void parentHierarchyChanged() override              { if (isShowing()) grabKeyboardFocus(); }

private:
    ui::Button stay { "Keep Playing", ui::Icon::none, "Keep Playing", ui::Button::Face::solid }, leave { "Quit", ui::Icon::none, "Quit", ui::Button::Face::solid };

    juce::Rectangle<int> box() const            { return getLocalBounds().withSizeKeepingCentre (340, 124); }
};
}
