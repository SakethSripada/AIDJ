#include "Dropdown.h"

namespace spritz::ui
{
Dropdown::Dropdown (juce::String name)
{
    setName (name);
    setTitle (name);
    setWantsKeyboardFocus (true);
    setHasFocusOutline (true);
    setMouseClickGrabsKeyboardFocus (false);
}

void Dropdown::setItems (std::vector<Item> i)       { items = std::move (i); repaint(); }
void Dropdown::setSelected (int id)                 { if (std::exchange (selected, id) != id) repaint(); }

void Dropdown::paint (juce::Graphics& g)
{
    const auto area = getLocalBounds().toFloat();
    const bool isOver = isMouseOver() && isEnabled();
    if (isOpen) drawRaised (g, area, shade::onFace, size::radiusControl);
    else        drawSunk (g, area, size::radiusControl, isOver ? color::wellHover : color::well);

    auto content = getLocalBounds().withTrimmedLeft (8).withTrimmedRight (4);
    g.setColour (isOpen ? color::ink : ! isEnabled() ? color::textOff : isOver ? color::text : color::text3);
    drawIcon (g, Icon::chevronDown, content.removeFromRight (12).toFloat(), 12.0f);
    content.removeFromRight (4);

    const auto found = std::find_if (items.begin(), items.end(), [this] (auto& i) { return i.id == selected; });
    const bool isKnown = found != items.end();
    g.setColour (isOpen ? color::ink : ! isEnabled() ? color::textOff : isKnown ? color::text : color::text3);
    drawText (g, isKnown ? found->text : textWhenNone, TextStyle::body, content);
}

bool Dropdown::keyPressed (const juce::KeyPress& key)
{
    if (! hasKeyboardFocus (false) || (key != juce::KeyPress::returnKey && key != juce::KeyPress::spaceKey)) return false;
    open();
    return true;
}

void Dropdown::open()
{
    juce::PopupMenu menu;
    for (auto& i : items)
    {
        if (i.startsGroup) menu.addSeparator();
        menu.addItem (i.id, i.text, true, i.id == selected);
    }

    isOpen = true;
    repaint();
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withItemThatMustBeVisible (selected)
                            .withInitiallySelectedItem (selected).withMinimumWidth (getWidth()).withStandardItemHeight (24),
                        [safe = juce::Component::SafePointer (this)] (int id)
    {
        if (safe == nullptr) return;
        safe->isOpen = false;
        safe->repaint();
        if (id != 0) safe->choose (id);
    });
}

void Dropdown::choose (int id)
{
    if (id == selected) return;
    setSelected (id);
    if (onChange) onChange (id);
}
}
