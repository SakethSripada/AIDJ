#pragma once

#include "ui/controls/Button.h"

namespace spritz::ui
{
/** Appears under the transport while something needs the user: one sentence, and what can be
    done about it. Work can go on without answering. */
class NoticeBar final : public juce::Component
{
public:
    struct Choice
    {
        juce::String name;
        std::function<void()> run;
    };

    NoticeBar()                                 { setOpaque (true); }

    /** Tells the window that the bar came or went, so that it lays itself out again. */
    std::function<void()> onVisibilityChanged;

    void show (const juce::String& newText, std::vector<Choice> choices)
    {
        if (text == newText && isVisible()) return;
        text = newText;
        setTitle (text);
        buttons.clear();

        for (auto& choice : choices)
        {
            buttons.push_back (std::make_unique<Button> (choice.name, Icon::none, choice.name, Button::Face::solid));
            buttons.back()->setToggleState (buttons.size() == 1, juce::dontSendNotification);      // the main one comes first
            addAndMakeVisible (*buttons.back());

            // Later, because what the choice does may replace these buttons.
            buttons.back()->onClick = [bar = SafePointer (this), run = std::move (choice.run)]
            {
                juce::MessageManager::callAsync ([bar, run] { if (bar != nullptr) run(); });
            };
        }

        resized();
        repaint();
        setShown (true);
    }

    void hide()                                 { setShown (false); }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (color::raised);
        drawDot (g, { (float) size::inset + 4.0f, (float) getHeight() / 2.0f }, 7.0f, color::warning);
        g.setColour (color::text);
        drawText (g, text, TextStyle::strong, getLocalBounds().withLeft (size::inset + 16).withRight ((buttons.empty() ? getWidth() : buttons.front()->getX()) - size::inset));
    }

    void resized() override
    {
        auto area = getLocalBounds().withTrimmedRight (size::relatedGap);

        for (auto button = buttons.rbegin(); button != buttons.rend(); ++button)
        {
            const int width = (*button)->idealWidth();
            (*button)->setBounds (area.removeFromRight (width).withSizeKeepingCentre (width, 20));
            area.removeFromRight (size::gap);
        }
    }

private:
    juce::String text;
    std::vector<std::unique_ptr<Button>> buttons;

    void setShown (bool shouldShow)
    {
        const bool wasShown = isVisible();
        setVisible (shouldShow);
        if (shouldShow != wasShown && onVisibilityChanged) onVisibilityChanged();
    }
};
}
