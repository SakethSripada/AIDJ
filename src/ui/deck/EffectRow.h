#pragma once

#include "ui/Source.h"
#include "ui/controls/ParamLink.h"

namespace spritz::ui
{
/** Three slots for effects. Each shows one of the eight that a deck has, so what the plan uses comes into view by
    itself. The name switches it, or throws it in for as long as it is held; the bar is how much is heard, and what is
    written at the right is its length, behind which everything else about it can be set. */
class EffectRow final : public juce::Component, public HintSource
{
public:
    EffectRow (Source&, int deck);

    void frame (double seconds);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { hovered = -1; repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    static constexpr int slots = 3;
    juce::Rectangle<int> slotArea (int) const;

private:
    struct Slot
    {
        engine::Fx fx {};
        float amount = 0, setting = 0;
        Holder holder = Holder::nobody;
        bool operator== (const Slot&) const = default;
    };

    Source& source;
    const int deck;
    std::array<Slot, slots> shown;
    std::array<double, slots> movedAt {};
    std::array<float, engine::numFx> lastAmounts;   // what switching an effect on brings back
    int hovered = -1, pressed = -1, thrown = -1;
    juce::uint32 thrownAt = 0;
    FineDrag drag;

    int slotAt (juce::Point<int>) const;
    juce::Rectangle<int> nameArea (int) const, barArea (int) const, settingArea (int) const;
    void choose (int slot);
};
}
