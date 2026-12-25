#pragma once

#include "ui/Source.h"
#include "ui/support/Hint.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace spritz::ui
{
/** What is on a deck: number, picture, title, and in fixed columns the time, the key and the tempo. When it gets
    narrow the title gives way, never a number. */
class DeckHeader final : public juce::Component, public HintSource
{
public:
    DeckHeader (Source&, int deck);

    void setFocused (bool);                     // the deck that the keyboard plays
    std::function<void()> onMenu;               // a click on the title or the tempo
    std::function<void()> onFocus, onSwitch;
    std::function<void (TrackId)> onShowInfo;   // a double click on the title
    /** Offers the other deck that shares this place, 3 beside 1 and 4 beside 2. */
    void setSwitchable (bool);

    void frame();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;      // the track, to another deck or a crate
    void mouseDoubleClick (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    /** All that is written here, so that a change of any of it is seen by comparing. */
    struct Text
    {
        juce::String title, artist, time, timeLabel, key, bpm, pitch;
        TrackId track = 0;
        bool isEnding = false, isKeyFitting = false, hasPicture = false;
        bool operator== (const Text&) const = default;
    };

    Source& source;
    const int deck;
    Text shown;
    bool isFocused = false, showsElapsed = false, isSwitchable = false, isOtherPlaying = false;

    int other() const                           { return (deck + 2) % 4; }
    juce::Rectangle<int> otherArea() const      { return { 0, getHeight() - 19, 22, 17 }; }
    Text read() const;
    juce::Rectangle<int> timeColumn() const, keyColumn() const, tempoColumn() const;
    bool isOnTitle (juce::Point<int>) const;
};
}
