#pragma once

#include "ui/Source.h"
#include "ui/controls/Fader.h"
#include "ui/controls/ParamLink.h"
#include "ui/controls/PressButton.h"
#include "ui/deck/ControlRow.h"
#include "ui/deck/DeckHeader.h"
#include "ui/deck/EffectRow.h"
#include "ui/deck/GridPanel.h"
#include "ui/deck/PadGrid.h"
#include "ui/deck/Platter.h"
#include "ui/deck/StemBars.h"
#include "ui/shell/NoticeBar.h"
#include "ui/support/TrackDrag.h"
#include "ui/wave/Overview.h"

namespace spritz::ui
{
/** One deck. The full form has everything; the compact one, for four decks, is header, overview and a row each of
    effects, buttons and pads; the mini one, for a large library, is the first two beside play and cue. */
class DeckView final : public juce::Component, public HintSource, public juce::DragAndDropTarget
{
public:
    enum class Form { full, compact, mini };

    DeckView (Source&, const PlannedMoves&, int deck);

    const int deck;

    void setForm (Form);
    Form getForm() const                        { return form; }
    void setFocused (bool f)                    { header.setFocused (f); }

    void setSwitchable (bool s)                 { header.setSwitchable (s); }

    std::function<void (int deck)> onFocus, onSwitch;       // onSwitch: to the deck that is asked for
    /** A track was dropped here. */
    std::function<void (int deck, const juce::var&, juce::ModifierKeys)> onDrop;
    DropQuestion onAskDrop;
    std::function<void (int deck)> onEditGrid;
    std::function<void (TrackId)> onShowInfo;
    ChooseSound onChooseSound;
    std::function<void (int from, int to)> onCopy;

    GridPanel& gridPanel()                      { return grid; }
    /** Puts the tools for the beat grid where the pads and stems are, or takes them away. */
    void showGridPanel (bool);

    /** Everything that can be set on this deck, for a right click and for the menu of the window. */
    juce::PopupMenu menu();

    PadGrid& padGrid()                          { return pads; }
    void frame (double seconds, double sinceLast);
    /** A sentence about this deck, under its header, as long as its cause lasts. */
    void showNotice (const juce::String&, std::vector<NoticeBar::Choice>);
    void hideNotice()                           { notice.hide(); }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;

private:
    struct Coming { juce::String title, when; bool operator== (const Coming&) const = default; };

    Source& source;
    const PlannedMoves& moves;
    Coming coming;                              // what the plan puts on this deck next, while it is empty
    Form form = Form::full;
    bool isEmpty = false, isDropTarget = false, isGridShown = false;
    DropAnswer dropAnswer;

    DeckHeader header;
    Overview overview;
    PressButton sync, cue, play;
    Platter platter;
    PadGrid pads;
    StemBars stems;
    Fader pitch;
    EffectRow effects;
    GridPanel grid;
    ControlRow controls;
    NoticeBar notice;

    void setUpButtons();
    void layOutFull (juce::Rectangle<int>);
    void layOutCompact (juce::Rectangle<int>);
    void showParts();
    void openMenu();
    double pitchNow() const;
    Coming comingNow() const;
};
}
