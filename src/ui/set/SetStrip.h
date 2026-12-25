#pragma once

#include "ui/Source.h"
#include "ui/plan/PlannedMoves.h"
#include "ui/support/HeldDrag.h"
#include "ui/support/Hint.h"
#include "ui/support/Motion.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace spritz::ui
{
/** The whole set on one axis of bars, in two rows for the decks at the left and at the right, so that every
    overlap is a mix. Now is at a quarter of the width until somebody looks elsewhere. */
class SetStrip final : public juce::Component, public HintSource, public juce::DragAndDropTarget
{
public:
    SetStrip (Source&, const PlannedMoves&);

    std::function<void (double setBeat)> onLook;
    std::function<void (int mix)> onMixOpened;
    std::function<void (const juce::String& problem)> onProblem;

    void frame (double seconds, double sinceLast);

    /** Where a beat of the set is, and which beat is somewhere. */
    double xOf (double beat) const;
    double beatAt (double x) const;
    juce::Rectangle<int> blockArea (const plan::Timeline::Place&) const;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override       { hovered = 0; repaint(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override       { dropAfter = -1; repaint(); }
    void itemDropped (const SourceDetails&) override;

private:
    Source& source;
    const PlannedMoves& moves;
    motion::Glide pixelsPerBar { 0.0 }, away;       // away: bars that the view has been moved from now
    std::shared_ptr<const session::State> drawn;
    int drawnShift = -1, hovered = 0, dropAfter = -1;
    double lookedAt = 0.0, clock = 0.0, awayBefore = 0.0;

    HeldDrag held;
    int dragged = 0, draggedPhrases = 0;            // the item, and by how many phrases of 8 bars

    double nowBeat() const                          { return source.snapshot().beat; }
    const plan::Timeline* timeline() const;
    const plan::Timeline::Place* placeAt (juce::Point<int>) const;
    int itemBefore (double beat) const;             // 0 for none
    void paintBlock (juce::Graphics&, const plan::Timeline::Place&) const;
    void edit (const juce::String& script, const juce::String& label);
};
}
