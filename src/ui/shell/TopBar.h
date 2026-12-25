#pragma once

#include "ui/agent/AgentStatus.h"
#include "ui/controls/Meter.h"
#include "ui/controls/TextTabs.h"

namespace spritz::ui
{
/** What holds for the whole set: its tempo and place at the left, who plays in the middle, and at the
    right the layout, the recording and the level that goes out. */
class TopBar final : public juce::Component, public HintSource
{
public:
    TopBar (Source&, const PlannedMoves&);

    std::function<void (bool four)> onDecksChosen;
    std::function<void()> onSettings;
    std::function<void (juce::Component& button)> onMenu;
    void setFourDecks (bool f)                  { decks.setSelected (f ? 1 : 0); }
    AgentStatus& agent()                        { return status; }
    /** Room for the window's own buttons, where they lie in the bar. */
    void setLeftMargin (int m)                  { leftMargin = m; resized(); repaint(); }

    void frame (double seconds);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    struct Numbers { juce::String bpm, place, phrase, clock, recorded; bool operator== (const Numbers&) const = default; };

    Source& source;
    const PlannedMoves& moves;
    AgentStatus status;
    TextTabs decks { { "2 Decks", "4 Decks" }, "Layout" };
    Button menu { "Menu", Icon::list };
    Button settings { "Settings", Icon::settings };
    Numbers shown;
    std::array<Ballistics, 2> levels;
    std::array<int, 2> drawnLevels {};
    int leftMargin = 0;
    double recordingSince = -1.0;
    bool isRecording = false;

    juce::Rectangle<int> meterArea() const, recordArea() const, clockArea() const;
};
}
