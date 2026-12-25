#pragma once

#include "ui/controls/Button.h"

namespace spritz::ui
{
/** Two to four exclusive options side by side. */
class Segmented final : public juce::Component, public HintSource, public juce::SettableTooltipClient
{
public:
    struct Option { Icon icon = Icon::none; juce::String label, name, shortcut; };

    Segmented (juce::String name, std::vector<Option>);

    std::function<void (int)> onChange;
    int getSelected() const                 { return selected; }
    void setSelected (int);                 // reports nothing
    int idealWidth() const;

    /** For one that chooses a page, so that it doesn't outweigh what is on the page. */
    void setQuiet (bool q)                  { isQuiet = q; repaint(); }

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { hovered = -1; repaint(); }
    void enablementChanged() override                       { repaint(); }
    juce::String getTooltip() override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    std::vector<Option> options;
    int selected = 0, hovered = -1;
    bool isQuiet = false;

    int widthOf (const Option&) const;
    int optionAt (int x) const;
};
}
