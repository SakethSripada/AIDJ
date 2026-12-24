#pragma once

#include "ui/Source.h"
#include "ui/controls/TextTabs.h"

namespace aidj::ui
{
/** Eight pads, and what they do: hot cues, loops, jumps, rolls, or the rest. */
class PadGrid final : public juce::Component, public HintSource
{
public:
    enum class Mode { hotCue, loop, jump, roll, more };

    PadGrid (Source&, int deck);

    void setMode (Mode);
    Mode getMode() const                        { return mode; }
    /** One row, with letters only and without the modes. */
    void setCompact (bool);

    /** For the keyboard as well. */
    void press (int pad);
    void release (int pad);

    void frame();
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { hovered = -1; repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    static constexpr int count = 8;
    juce::Rectangle<int> padArea (int) const;

private:
    struct Pad
    {
        juce::String mark, name;
        juce::Colour edge;                      // transparent: nothing is set there
        bool isOn = false, isSet = false;
        bool operator== (const Pad&) const = default;
    };

    Source& source;
    const int deck;
    Mode mode = Mode::hotCue;
    TextTabs tabs { { "Hot Cue", "Loop", "Jump", "Roll", "More" }, "Pads" };
    std::array<Pad, count> pads;
    int hovered = -1, held = -1;
    bool isCompact = false;

    Pad read (int) const;
    int padAt (juce::Point<int>) const;
    void openCueMenu (int slot);
    void updateCue (int slot, const std::function<void (Cue&)>&);
};
}
