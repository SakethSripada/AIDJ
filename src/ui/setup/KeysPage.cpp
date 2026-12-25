#include "KeysPage.h"
#include "ui/shell/Shortcuts.h"
#include "ui/theme/Text.h"

namespace spritz::ui
{
KeysPage::KeysPage (SetupHost& h) : SetupPage (h)
{
    for (auto& s : allShortcuts())
    {
        const juce::String name (s.name);
        const auto key = shortcutText (s.action, s.argument);
        const auto same = std::find_if (rows.begin(), rows.end(), [&] (auto& r) { return r.name == name; });
        if (same == rows.end()) rows.push_back ({ name, key });
        else                    same->keys << (same->keys.containsChar (' ') || key.length() > 1 ? ", " : " ") << key;
    }
}

void KeysPage::paint (juce::Graphics& g)
{
    constexpr int rowHeight = 22, gap = 28;
    const int perColumn = ((int) rows.size() + 1) / 2, width = (getWidth() - gap) / 2;

    for (int i = 0; i < (int) rows.size(); ++i)
    {
        const auto& row = rows[(std::size_t) i];
        auto area = juce::Rectangle<int> (i / perColumn * (width + gap), i % perColumn * rowHeight, width, rowHeight);
        const auto keys = area.removeFromRight (juce::roundToInt (textWidth (row.keys, TextStyle::strong)) + 4);
        g.setColour (color::text);
        drawText (g, row.keys, TextStyle::strong, keys, juce::Justification::centredRight);
        g.setColour (color::text2);
        drawText (g, row.name, TextStyle::body, area);
        g.setColour (color::line);
        g.fillRect (area.getX(), area.getBottom() - 1, width, 1);
    }
}
}
