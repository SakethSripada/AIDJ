#include "TextTabs.h"

namespace spritz::ui
{
TextTabs::TextTabs (juce::StringArray n, juce::String what) : names (std::move (n)), kind (std::move (what))   { setTitle (kind); }

void TextTabs::setSelected (int i)      { if (std::exchange (selected, i) != i) repaint(); }

int TextTabs::idealWidth() const
{
    float width = 0.0f;
    for (auto& n : names) width += std::ceil (textWidth (n, TextStyle::label)) + (float) gap;
    return (int) width - gap;
}

void TextTabs::resized()
{
    places.clear();
    int x = 0;
    const int spare = names.isEmpty() ? 0 : juce::jmax (0, getWidth() - idealWidth()) / juce::jmax (1, names.size() - 1);
    const int between = juce::jmin (gap + spare, 24);

    for (auto& n : names)
    {
        const int width = (int) std::ceil (textWidth (n, TextStyle::label));
        places.emplace_back (x, 0, width, getHeight());
        x += width + between;
    }
}

void TextTabs::paint (juce::Graphics& g)
{
    for (int i = 0; i < names.size(); ++i)
    {
        const auto area = places[(std::size_t) i];
        g.setColour (i == selected || i == hovered ? color::text : color::text3);
        drawText (g, names[i], TextStyle::label, area.withTrimmedBottom (3));
        if (i != selected) continue;
        g.setColour (color::on);
        g.fillRect (area.withTop (area.getBottom() - 2));
    }
}

int TextTabs::tabAt (int x) const
{
    for (int i = 0; i < (int) places.size(); ++i)
        if (places[(std::size_t) i].expanded (6, 0).contains (x, 0)) return i;
    return -1;
}

void TextTabs::mouseDown (const juce::MouseEvent& e)
{
    const int i = tabAt (e.x);
    if (i < 0 || i == selected) return;
    setSelected (i);
    if (onChange) onChange (i);
}

void TextTabs::mouseMove (const juce::MouseEvent& e)    { if (const int i = tabAt (e.x); std::exchange (hovered, i) != i) repaint(); }

Hint TextTabs::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int i = tabAt (p.x);
    return i < 0 ? Hint { kind, {} } : Hint { kind + ": " + names[i], { { "Click", "Show" } } };
}
}
