#pragma once

#include "ui/Source.h"
#include "ui/deck/GridEdit.h"
#include "ui/plan/PlannedMoves.h"
#include "ui/support/Hint.h"
#include "ui/support/Motion.h"
#include "ui/support/TrackDrag.h"
#include "ui/theme/Text.h"
#include "ui/wave/PixelCanvas.h"
#include "ui/wave/WaveLane.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace spritz::ui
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
    double playhead() const                     { return playheadPart; }

    void zoomBy (double factor);
    double pixelsPerBeat() const                { return zoom.value(); }
    /** Shows another place of the set for a while, without playing it. */
    void lookAt (double setBeat);
    void lookAtNow();

    void frame (double seconds, double sinceLast);

    /** Shows the lines of a grid that is being edited, and lets them be dragged. Null to end that. */
    void editGrid (int deck, GridEdit*);

    /** Takes back the drag that is going on. False if there is none. */
    bool cancelDrag();
    /** Takes the chosen move out of the plan. False if none is chosen. */
    bool removeChosenMove();
    bool dropChosenMove()                       { return std::exchange (chosen, std::nullopt).has_value(); }

    std::function<void (const PlannedMove&)> onMoveClicked;
    std::function<void (const std::string& script, const juce::String& label)> onEdit;
    std::function<void (const juce::String& problem)> onProblem;
    std::function<void (int deck)> onEditGrid;
    /** A track was dropped on a deck's lane. */
    std::function<void (int deck, const juce::var& what, juce::ModifierKeys)> onDrop;
    DropQuestion onAskDrop;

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

    // Where things were painted last, for tests. Empty if they weren't.
    juce::Rectangle<int> flagOf (int deck, int slot) const;
    juce::Rectangle<int> loopBarOf (int deck) const;
    juce::Rectangle<int> areaOf (const PlannedMove&) const;
    const std::optional<PlannedMove>& chosenMove() const    { return chosen; }

private:
    struct Label { juce::Rectangle<int> area; juce::String text; TextStyle style; juce::Colour color; };
    struct MoveMark { juce::Rectangle<int> area; PlannedMove move; };
    struct CueMark { juce::Rectangle<int> flag; int deck, slot; double secondsPerPixel; };
    struct LoopMark { juce::Rectangle<int> bar; int deck; };
    struct LoopSpan { double start = 0, beats = 0; };

    Source& source;
    const PlannedMoves& moves;
    std::vector<int> decks;
    Style style = Style::bands;
    double playheadPart = 0.36;
    motion::Glide zoom { 34.0 }, ahead;
    double lookingSince = 0.0, clock = 0.0;
    int dropLane = -1;
    DropAnswer dropAnswer;
    int gridDeck = -1;
    GridEdit* gridEdit = nullptr;

    engine::Snapshot drawn;                         // what the last picture shows
    const void* drawnState = nullptr;
    double drawnAt = -1.0;
    bool isStill() const;

    /** What a lane shows of its track besides where that is. */
    struct Showing
    {
        TrackId track = 0;
        bool hasWave = false, wasTaken = false;
        double waited = 0;                      // how far ahead of the playhead it stood, in beats
        motion::Glide slide;                    // to the playhead, after a hand has taken it
        motion::Glide arrived { 1.0 };          // the part of a new wave that is there, from the left
    };
    std::array<Showing, engine::maxDecks> showing;

    // Kept from frame to frame so that painting doesn't allocate.
    juce::Image image;
    BandColumns columns;
    WaveColors colors;
    std::vector<juce::uint32> behind;
    std::vector<Label> labels;
    std::vector<MoveMark> moveMarks;
    std::vector<CueMark> cueMarks;
    std::vector<LoopMark> loopMarks;

    // The drag that is going on.
    enum class Drag { none, nudge, scratch, loopStart, loopEnd, loopBody, cue, move, grid } drag = Drag::none;
    int dragDeck = -1, dragSlot = -1;
    double dragged = 0.0, dragValue = 0.0;
    bool hasMoved = false;                      // far enough that it isn't a click
    LoopSpan loopBefore;
    double cueSeconds = -1.0;                   // where the dragged cue would be, below 0 for where it is
    std::optional<PlannedMove> chosen, carried;
    double carriedBeats = 0.0;

    double limitZoom (double) const;
    int laneAt (int y) const;
    const BeatGrid* gridOf (int deck, const Track&) const;
    void follow (int deck, double sinceLast);
    void dragLoop (const juce::MouseEvent&);
    void dragCue (const juce::MouseEvent&);
    void dropCue();
    void openCueMenu (const CueMark&);
    void openMoveMenu (const PlannedMove&);
    void openLaneMenu (int deck, std::optional<double> beat = {});     // the beat of the set under the mouse
    juce::PopupMenu menuOfMoves (int deck, double beat);
    void paintLane (PixelCanvas&, int index, const WaveAxis&, float scale);
    void paintWave (PixelCanvas&, const WaveLane&, juce::Rectangle<int> area, const WaveAxis&, int stem);
    void paintGrid (const WaveLane&, juce::Rectangle<int> area, const WaveAxis&, float scale);
    void paintMarks (PixelCanvas&, const WaveLane&, juce::Rectangle<int> area, const WaveAxis&, float scale);
    void paintSections (PixelCanvas&, const WaveLane::Part&, const WaveStretch&, juce::Rectangle<int> area, const WaveAxis&, float scale);
    void paintCues (PixelCanvas&, const WaveLane&, const WaveLane::Part&, const WaveStretch&, juce::Rectangle<int> area, const WaveAxis&, float scale);
    void paintLoop (PixelCanvas&, const WaveLane&, const WaveStretch&, const BeatGrid&, juce::Rectangle<int> area, const WaveAxis&, float scale);
    void paintMoves (PixelCanvas&, const WaveLane&, juce::Rectangle<int> area, const WaveAxis&, float scale);
    void paintRuler (PixelCanvas&, const WaveAxis&, float scale);
    void paintHeaders (juce::Graphics&);
    void paintDrop (juce::Graphics&);
    void addLabel (juce::Rectangle<int> inPixels, float scale, juce::String, TextStyle, juce::Colour);
};
}
