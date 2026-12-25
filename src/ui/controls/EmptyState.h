#pragma once

#include "ui/controls/Button.h"

namespace spritz::ui
{
/** What a view shows when it has nothing to edit: one sentence, and the action that helps. */
class EmptyState final : public juce::Component
{
public:
    EmptyState()
    {
        setInterceptsMouseClicks (false, true);
        addChildComponent (button);
    }

    void show (const juce::String& newText, const juce::String& action = {}, std::function<void()> run = {})
    {
        text = newText;
        button.setButtonText (action);
        button.setLabel (action);
        button.setVisible (action.isNotEmpty());
        button.onClick = std::move (run);
        setVisible (true);
        resized();
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (color::text2);
        drawText (g, text, TextStyle::body, getLocalBounds().withHeight (18).withY (getHeight() / 2 - (button.isVisible() ? 26 : 9)), juce::Justification::centred);
    }

    void resized() override
    {
        button.setBounds (getLocalBounds().withSizeKeepingCentre (button.idealWidth(), size::controlHeight).translated (0, 14));
    }

private:
    juce::String text;
    Button button { "Action", Icon::none, " ", Button::Face::solid };
};
}
