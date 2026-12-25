#include "SettingsPanel.h"
#include "ui/setup/AboutPage.h"
#include "ui/setup/AgentsPage.h"
#include "ui/setup/AudioPage.h"
#include "ui/setup/KeysPage.h"
#include "ui/setup/LibraryPage.h"
#include "ui/setup/PlayingPage.h"
#include "ui/setup/RecordingPage.h"
#include "ui/setup/StemsPage.h"

namespace spritz::ui
{
SettingsPanel::SettingsPanel (SetupHost& host, std::unique_ptr<SetupPage> controllers)
{
    setTitle ("Settings");
    setOpaque (true);
    setWantsKeyboardFocus (true);
    entries.push_back ({ Tab::audio, "Audio", std::make_unique<AudioPage> (host) });
    entries.push_back ({ Tab::playing, "Playing", std::make_unique<PlayingPage> (host) });
    entries.push_back ({ Tab::library, "Library", std::make_unique<LibraryPage> (host) });
    if (controllers != nullptr) entries.push_back ({ Tab::controllers, "Controllers", std::move (controllers) });
    entries.push_back ({ Tab::keys, "Keys", std::make_unique<KeysPage> (host) });
    entries.push_back ({ Tab::agents, "Agents", std::make_unique<AgentsPage> (host) });
    entries.push_back ({ Tab::recording, "Recording", std::make_unique<RecordingPage> (host) });
    entries.push_back ({ Tab::stems, "Stems", std::make_unique<StemsPage> (host) });
    entries.push_back ({ Tab::about, "About", std::make_unique<AboutPage> (host) });
    for (auto& e : entries) addChildComponent (*e.page);

    setSize (width, height);
    show (Tab::audio);
    startTimerHz (4);
}

int SettingsPanel::indexOf (Tab t) const
{
    for (int i = 0; i < (int) entries.size(); ++i) if (entries[(std::size_t) i].tab == t) return i;
    return 0;
}

void SettingsPanel::show (Tab t)
{
    current = entries[(std::size_t) indexOf (t)].tab;
    refresh();
    for (auto& e : entries) e.page->setVisible (e.tab == current);
    repaint();
}

juce::Rectangle<int> SettingsPanel::rowOf (int i) const     { return { 8, 12 + i * rowHeight, listWidth - 16, rowHeight - 2 }; }

int SettingsPanel::entryAt (juce::Point<int> p) const
{
    for (int i = 0; i < (int) entries.size(); ++i) if (rowOf (i).contains (p)) return i;
    return -1;
}

void SettingsPanel::mouseDown (const juce::MouseEvent& e)
{
    if (const int i = entryAt (e.getPosition()); i >= 0) show (entries[(std::size_t) i].tab);
}

void SettingsPanel::mouseMove (const juce::MouseEvent& e)
{
    if (const int i = entryAt (e.getPosition()); std::exchange (hovered, i) != i) repaint();
}

bool SettingsPanel::keyPressed (const juce::KeyPress& key)
{
    const int by = key == juce::KeyPress::upKey ? -1 : key == juce::KeyPress::downKey ? 1 : 0;
    if (by == 0) return false;
    show (entries[(std::size_t) juce::jlimit (0, (int) entries.size() - 1, indexOf (current) + by)].tab);
    return true;
}

void SettingsPanel::resized()
{
    const auto area = getLocalBounds().withTrimmedLeft (listWidth).reduced (24, 20);
    for (auto& e : entries) e.page->setBounds (area);
}

void SettingsPanel::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    g.setColour (color::canvas);
    g.fillRect (0, 0, listWidth, getHeight());

    for (int i = 0; i < (int) entries.size(); ++i)
    {
        const auto row = rowOf (i);
        const bool isChosen = entries[(std::size_t) i].tab == current;
        if (isChosen || i == hovered) fillRounded (g, row.toFloat(), isChosen ? color::row : color::rowHover, size::radiusItem);
        g.setColour (isChosen ? color::text : color::text2);
        drawText (g, entries[(std::size_t) i].name, isChosen ? TextStyle::strong : TextStyle::body, row.withTrimmedLeft (10));
    }
}
}
