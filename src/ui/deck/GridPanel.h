#pragma once

#include "ui/Source.h"
#include "ui/controls/PressButton.h"
#include "ui/deck/GridEdit.h"

namespace spritz::ui
{
/** Corrects the beat grid of the track on a deck. It stands where the pads and stems are, and the lines move in the
    waves above. Enter saves, Escape leaves everything as it was. */
class GridPanel final : public juce::Component, public HintSource
{
public:
    GridPanel (Source&, int deck);

    /** False if there is no track with an analysis to work on. */
    bool open();
    void close (bool shouldSave);
    bool isOpen() const                         { return track != 0; }
    /** The lines as they are now, for the waves. Null when it isn't open. */
    GridEdit* edit()                            { return isOpen() ? &work : nullptr; }
    void tap();
    void undo()                                 { work.undo(); }

    std::function<void()> onClose;

    void setCompact (bool c)                    { isCompact = c; resized(); }
    void frame (double seconds);
    void resized() override;
    void paint (juce::Graphics& g) override     { g.fillAll (color::panel); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override     { return { "Beat grid", { { "Drag in the waves", "Move the lines" }, { "Enter", "Save" }, { "Esc", "Leave it" } } }; }

private:
    enum Part { back10, back1, on1, on10, beatHere, downbeatHere, slower, tempo, faster, half, twice, tapping, lock, undoing, cancel, save, numParts };

    Source& source;
    const int deck;
    GridEdit work;
    TrackId track = 0;
    bool isCompact = false, isLocked = false;
    double now = 0.0;
    std::array<std::unique_ptr<PressButton>, numParts> parts;

    double place() const                        { return source.snapshot().decks[(std::size_t) deck].sourceSeconds; }
    void act (Part);
    void askForTempo();
};
}
