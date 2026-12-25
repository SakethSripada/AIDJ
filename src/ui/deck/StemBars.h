#pragma once

#include "ui/Source.h"
#include "ui/controls/ValueControl.h"

namespace spritz::ui
{
/** The four parts of a track, always in view because they are what a mix is made of now. Each bar is as long as its
    part is loud: a click mutes, a drag sets the level, a double click leaves only this one. */
class StemBars final : public juce::Component, public HintSource
{
public:
    StemBars (Source&, int deck);

    /** One row of buttons. */
    void setCompact (bool c)                    { isCompact = c; repaint(); }

    void frame (double seconds);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { hovered = -1; repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    juce::Rectangle<int> barArea (int row) const;

private:
    struct Bar { float gain = 1; Holder holder = Holder::nobody; bool operator== (const Bar&) const = default; };

    Source& source;
    const int deck;
    std::array<Bar, numStems> bars;
    std::array<double, numStems> movedAt {};
    bool isCompact = false, hasStems = false, isDragging = false, isSwitched = false;
    double clock = 0.0, pressedAt = 0.0;
    int hovered = -1, pressed = -1;
    FineDrag drag;

    int barAt (juce::Point<int>) const;
    void mute (bool isDown);
};
}
