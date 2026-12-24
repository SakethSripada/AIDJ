#pragma once

#include "ui/Source.h"
#include "ui/plan/PlannedMoves.h"
#include "ui/support/Hint.h"
#include "ui/support/Motion.h"
#include "ui/theme/Text.h"
#include "ui/wave/PixelCanvas.h"
#include "ui/wave/WaveLane.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace aidj::ui
{
/** The scrolling waves of all decks on one musical axis. What is heard now is at the playhead; what the plan
    will do comes toward it from the right. One opaque component that writes all of its pixels in every frame. */
class WaveZone final : public juce::Component, public HintSource, public juce::DragAndDropTarget
{
public:
    enum class Style { bands, deckColor, stems };

    WaveZone (Source&, const PlannedMoves&);

    /** From top to bottom. */
    void setLanes (std::vector<int> decks);
    const std::vector<int>& getLanes() const    { return decks; }
    void setStyle (Style);
    Style getStyle() const                      { return style; }
    /** Where the playhead is, as a part of the width. */
    void setPlayhead (double part)              { playheadPart = part; repaint(); }

    void zoomBy (double factor);
    double pixelsPerBeat() const                { return zoom.value(); }
    /** Shows another place of the set for a while, without playing it. */
    void lookAt (double setBeat);
    void lookAtNow();

    void frame (double seconds, double sinceLast);

    std::function<void (const PlannedMove&)> onMoveClicked;
    /** A track was dropped on a deck's lane. */
    std::function<void (int deck, const juce::var& what, juce::ModifierKeys)> onDrop;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent&, float) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

    static constexpr int rulerHeight = 16;
    /** The part of a lane that shows its wave, and the ruler, in this component. */
    juce::Rectangle<int> laneArea (int index) const;
    juce::Rectangle<int> rulerArea() const;
    WaveAxis axis() const;                      // in our pixels

private:
    struct Label { juce::Rectangle<int> area; juce::String text; TextStyle style; juce::Colour color; };
    struct MoveMark { juce::Rectangle<int> area; PlannedMove move; };
    struct CueMark { juce::Rectangle<int> flag; int deck, slot; double secondsPerPixel; };

    Source& source;
    const PlannedMoves& moves;
    std::vector<int> decks;
    Style style = Style::bands;
    double playheadPart = 0.36;
    motion::Glide zoom { 34.0 }, ahead;
    double lookingSince = 0.0, clock = 0.0;
    int dropLane = -1;

    // Kept from frame to frame so that painting doesn't allocate.
    juce::Image image;
    BandColumns columns;
    WaveColors colors;
    std::vector<juce::uint32> behind;
    std::vector<Label> labels;
    std::vector<MoveMark> moveMarks;
    std::vector<CueMark> cueMarks;

    // The drag that is going on.
    enum class Drag { none, nudge, scratch, loopStart, loopEnd, cue } drag = Drag::none;
    int dragDeck = -1, dragSlot = -1;
    double dragged = 0.0, dragValue = 0.0, lastDragTime = 0.0;

    double limitZoom (double) const;
    int laneAt (int y) const;
    void paintLane (PixelCanvas&, int index, const WaveAxis&, float scale);
    void paintWave (PixelCanvas&, const WaveLane&, juce::Rectangle<int> area, const WaveAxis&, int stem);
    void paintGrid (const WaveLane&, juce::Rectangle<int> area, const WaveAxis&, float scale);
    void paintMarks (PixelCanvas&, const WaveLane&, juce::Rectangle<int> area, const WaveAxis&, float scale);
    void paintMoves (PixelCanvas&, const WaveLane&, juce::Rectangle<int> area, const WaveAxis&, float scale);
    void paintRuler (PixelCanvas&, const WaveAxis&, float scale);
    void paintHeaders (juce::Graphics&);
    void addLabel (juce::Rectangle<int> inPixels, float scale, juce::String, TextStyle, juce::Colour);
};
}
