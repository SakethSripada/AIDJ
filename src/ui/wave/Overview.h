#pragma once

#include "ui/Source.h"
#include "ui/plan/PlannedMoves.h"
#include "ui/support/Hint.h"
#include "ui/wave/PixelCanvas.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace spritz::ui
{
/** A half wave of a whole track, drawn once for each size. Also the previews in the library. */
juce::Image drawWholeTrack (juce::Graphics&, const analysis::Waveform&, int widthInPixels, int heightInPixels, float strength, juce::Colour behind);

/** The whole track of a deck: its wave, its sections above, cues, and how far it has come. */
class Overview final : public juce::Component, public HintSource
{
public:
    Overview (Source&, const PlannedMoves&, int deck);

    /** Repaints what is different from the last time. */
    void frame();

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override     { pointer = e.x; repaint(); }
    void mouseExit (const juce::MouseEvent&) override       { pointer = -1; repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    Source& source;
    const PlannedMoves& moves;
    const int deck;
    TrackRef track;
    std::shared_ptr<const analysis::Waveform> wave;
    juce::Image ahead, past;                    // the wave as it is before and after it was played
    int drawnX = -1, pointer = -1;
    double drawnExit = -1;

    double length() const;
    int xOf (double seconds) const;
    double exitSeconds() const;                 // where the plan leaves the track, or -1
    void jumpTo (int x);
};
}
