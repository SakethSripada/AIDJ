#pragma once

#include "ui/Source.h"
#include "ui/controls/PressButton.h"
#include "ui/controls/TextTabs.h"
#include "ui/deck/SampleMenu.h"

namespace spritz::ui
{
/** Eight pads, and what they do: hot cues, loops, jumps, rolls, samples, or the rest. The sampler has sixteen, eight
    of them on the decks at the left and eight on those at the right. */
class PadGrid final : public juce::Component, public HintSource, public juce::FileDragAndDropTarget
{
public:
    enum class Mode { hotCue, loop, jump, roll, sample, more };

    PadGrid (Source&, int deck);

    void setMode (Mode);
    Mode getMode() const                        { return mode; }
    /** One row, with letters only and the modes in a menu. */
    void setCompact (bool);

    ChooseSound onChooseSound;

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

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override   { hovered = -1; repaint(); }
    void filesDropped (const juce::StringArray&, int x, int y) override;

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
    TextTabs tabs { { "Cues", "Loop", "Jump", "Roll", "Sample", "More" }, "Pads" };
    PressButton modeButton { "What the pads do", "Cues" };
    std::array<Pad, count> pads;
    int hovered = -1, held = -1;
    bool isCompact = false;

    Pad read (int) const;
    int padAt (juce::Point<int>) const;
    juce::Rectangle<int> padsArea() const;
    int slotOf (int pad) const                  { return deck % 2 * count + pad; }
    void chooseMode();
};
}
