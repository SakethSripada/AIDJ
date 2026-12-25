#pragma once

#include "ui/controls/Button.h"

namespace spritz::ui
{
/** Pages by their names. The chosen one is bright, with a line under it. */
class TextTabs final : public juce::Component, public HintSource
{
public:
    explicit TextTabs (juce::StringArray, juce::String whatTheyAre);

    std::function<void (int)> onChange;
    int getSelected() const                     { return selected; }
    void setSelected (int);                     // reports nothing
    /** Between two names. Without one they share the width. */
    void setGap (int g)                         { gap = g; resized(); repaint(); }
    int idealWidth() const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { hovered = -1; repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    juce::StringArray names;
    juce::String kind;
    std::vector<juce::Rectangle<int>> places;
    int selected = 0, hovered = -1, gap = 14;

    int tabAt (int x) const;
};
}
