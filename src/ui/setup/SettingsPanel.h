#pragma once

#include "ui/setup/Page.h"
#include "ui/support/Hint.h"

namespace spritz::ui
{
/** The settings: a list of pages on the left, the chosen one beside it. Every choice takes effect at once. */
class SettingsPanel final : public juce::Component, private juce::Timer
{
public:
    enum class Tab { audio, playing, library, controllers, keys, agents, recording, stems, about };

    /** `controllers` is made by whoever has the MIDI devices; without one there is no such page. */
    SettingsPanel (SetupHost&, std::unique_ptr<SetupPage> controllers = {});

    void show (Tab);
    Tab shown() const                           { return current; }
    SetupPage& page (Tab t)                     { return *entries[(std::size_t) indexOf (t)].page; }
    void refresh()                              { page (current).refresh(); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { hovered = -1; repaint(); }
    bool keyPressed (const juce::KeyPress&) override;

    static constexpr int width = 760, height = 560, listWidth = 148, rowHeight = 28;

private:
    struct Entry { Tab tab; juce::String name; std::unique_ptr<SetupPage> page; };
    std::vector<Entry> entries;
    Tab current = Tab::audio;
    int hovered = -1;

    int indexOf (Tab) const;
    int entryAt (juce::Point<int>) const;
    juce::Rectangle<int> rowOf (int) const;
    void timerCallback() override               { if (isShowing()) refresh(); }
};
}
