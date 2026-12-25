#include "Segmented.h"

namespace spritz::ui
{
Segmented::Segmented (juce::String name, std::vector<Option> o) : options (std::move (o))
{
    setTitle (name);
}

int Segmented::widthOf (const Option& o) const
{
    const int text = o.label.isEmpty() ? 0 : juce::roundToInt (textWidth (o.label, TextStyle::label));
    return 16 + text + (o.icon != Icon::none ? 13 : 0);
}

int Segmented::idealWidth() const
{
    int width = 4 + (int) options.size() - 1;
    for (auto& o : options) width += widthOf (o);
    return width;
}

int Segmented::optionAt (int x) const
{
    int right = 2;

    for (int i = 0; i < (int) options.size(); ++i)
        if (right += widthOf (options[(std::size_t) i]) + 1; x < right)
            return i;

    return (int) options.size() - 1;
}

void Segmented::setSelected (int index)
{
    if (std::exchange (selected, index) != index) repaint();
}

void Segmented::paint (juce::Graphics& g)
{
    drawSunk (g, getLocalBounds().toFloat(), size::radiusControl);
    auto rest = getLocalBounds().reduced (2);       // the last line is the light under the well, as that of a cell is its shade

    for (int i = 0; i < (int) options.size(); ++i)
    {
        const auto& o = options[(std::size_t) i];
        const auto cell = rest.removeFromLeft (widthOf (o));
        rest.removeFromLeft (1);

        const auto flat = cell.toFloat().withTrimmedBottom (1.0f);
        if (i == selected && ! isEnabled()) fillRounded (g, flat, color::onButOff (color::on), size::radiusControl);
        else if (i == selected)             drawRaised (g, cell.toFloat(), isQuiet ? shade::face : shade::onFace, size::radiusControl);
        else if (i == hovered)              fillRounded (g, flat, color::control, size::radiusControl);

        g.setColour (i == selected ? (isQuiet && isEnabled() ? color::text : color::ink) : ! isEnabled() ? color::textOff : i == hovered ? color::text : color::text2);
        const auto content = cell.withY (0).withHeight (getHeight());       // in line with the controls beside it
        if (o.icon != Icon::none) drawIcon (g, o.icon, (o.label.isEmpty() ? content : content.withWidth (24)).toFloat(), 13.0f);
        if (o.label.isNotEmpty()) drawText (g, o.label, i == selected ? TextStyle::label : TextStyle::label, content, juce::Justification::centred);
    }
}

void Segmented::mouseDown (const juce::MouseEvent& e)
{
    const int index = optionAt (e.x);
    if (index == selected || ! isEnabled()) return;
    setSelected (index);
    if (onChange) onChange (index);
}

void Segmented::mouseMove (const juce::MouseEvent& e)
{
    if (const int index = optionAt (e.x); isEnabled() && std::exchange (hovered, index) != index) repaint();
}

juce::String Segmented::getTooltip()
{
    if (hovered < 0 || options[(std::size_t) hovered].label.isNotEmpty()) return {};
    const auto& o = options[(std::size_t) hovered];
    return o.name + (o.shortcut.isEmpty() ? "" : "\t" + o.shortcut);
}

Hint Segmented::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const auto& o = options[(std::size_t) optionAt (p.x)];
    Hint hint { o.name, { { "Click", "Choose" } } };
    if (o.shortcut.isNotEmpty()) hint.actions.push_back ({ o.shortcut, "Shortcut" });
    return hint;
}
}
