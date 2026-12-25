#pragma once

#include "ui/controls/Button.h"

namespace spritz::ui
{
/** Shows a value and opens a menu of others with it under the pointer. Opening is on mouse down, so press,
    drag and release makes one gesture. The wheel does nothing, because these choose sound cards. */
class Dropdown final : public juce::Component, public HintSource
{
public:
    struct Item { int id = 0; juce::String text; bool startsGroup = false; };

    explicit Dropdown (juce::String name);

    std::function<void (int id)> onChange;

    void setItems (std::vector<Item>);          // ids above 0
    void setSelected (int id);                  // reports nothing
    int getSelected() const                     { return selected; }
    const std::vector<Item>& getItems() const   { return items; }
    void setTextWhenNone (juce::String t)       { textWhenNone = std::move (t); repaint(); }
    void choose (int id);                       // as from the menu

    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override      { repaint(); }
    void mouseExit (const juce::MouseEvent&) override       { repaint(); }
    void enablementChanged() override                       { repaint(); }
    void mouseDown (const juce::MouseEvent&) override       { if (isEnabled()) open(); }
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override             { repaint(); }
    void focusLost (FocusChangeType) override               { repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override { return { getName(), { { "Click", "Choose" } } }; }

private:
    std::vector<Item> items;
    juce::String textWhenNone;
    int selected = 0;
    bool isOpen = false;

    void open();
};
}
