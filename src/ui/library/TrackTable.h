#pragma once

#include "ui/Source.h"
#include "ui/library/Columns.h"
#include "ui/library/WavePreviews.h"
#include "ui/plan/PlannedMoves.h"
#include "ui/support/HeldDrag.h"
#include "ui/support/Hint.h"
#include "ui/support/Motion.h"
#include <set>

namespace spritz::ui
{
/** The list of tracks. It draws the rows that are in view and keeps nothing for the others, so a library of a
    hundred thousand is as quick as one of ten. */
class TrackTable final : public juce::Component, public HintSource, public juce::DragAndDropTarget, private juce::ScrollBar::Listener
{
public:
    TrackTable (Source&, const PlannedMoves&);
    ~TrackTable() override;

    /** `shouldKeepPlace` is for the same list after a change in the library: rows stay where they are, although
        an analysis or an edit may have given them another place in the order. */
    void show (library::Matches, bool shouldKeepPlace);

    /** Where somebody was in a list, to come back to. */
    struct Memory { double scroll = 0.0; std::set<TrackId> selection; TrackId current = 0; };
    Memory memory() const;
    void remember (const Memory&);              // after show()
    const std::vector<library::Match>& items() const    { return matches.items; }

    std::function<void (library::SortBy, bool descending)> onSort;
    std::function<void (TrackId)> onLoad;
    /** Adds what can be done with these tracks to a menu. */
    std::function<void (juce::PopupMenu&, const std::vector<TrackId>&)> onMenu;
    /** Rows were dragged to before another one. Without it they can't be. */
    std::function<void (const std::vector<int>& rows, int to)> onReorder;
    void setCanReorder (bool c)                         { canReorder = c; }
    /** Listens to the focused track in the headphones, or stops that. While it goes on it follows the selection. */
    void togglePreview();

    std::vector<TrackId> selected() const;              // in the order of the rows
    std::vector<int> selectedRows() const;
    void selectRow (int row, juce::ModifierKeys = {});
    void moveSelection (int by, bool shouldExtend);
    void selectAll();
    int focusedRow() const                              { return current; }
    void rename (int row, ColumnId);
    void setSort (library::SortBy s, bool d)            { sort = s; isDescending = d; repaint(); }
    ColumnLayout& columns()                             { return layout; }
    const ColumnLayout& columns() const                 { return layout; }
    void columnsChanged()                               { resized(); repaint(); }

    void frame (double sinceLast);

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override   { dropAt = -1; repaint(); }
    void itemDropped (const SourceDetails&) override;

    juce::Rectangle<int> rowArea (int row) const;
    int rowAt (int y) const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override   { setHovered (-1); rest ({ -1, -1 }); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    static constexpr double previewFrom = 0.3;  // most intros say little about a track

    /** What is special about a track right now. */
    struct Marks
    {
        std::vector<std::pair<TrackId, int>> loaded;            // on which deck
        std::vector<TrackId> queued, played;                    // by the plan
        std::vector<Key> sounding;
        Source::Preview preview;
        bool operator== (const Marks& o) const  { return loaded == o.loaded && queued == o.queued && played == o.played && sounding == o.sounding && preview.track == o.preview.track && preview.at == o.preview.at; }
    };

    Source& source;
    const PlannedMoves& moves;
    library::Matches matches;
    ColumnLayout layout;
    WavePreviews previews;
    Marks marks;
    juce::ScrollBar scrollBar { true };
    motion::Glide scroll;                       // in pixels
    std::set<TrackId> selection;
    int current = -1, anchor = -1, hovered = -1;
    library::SortBy sort = library::SortBy::title;
    bool isDescending = false, shouldSelectOnUp = false;
    HeldDrag held;
    std::optional<ColumnId> resizedColumn;
    int widthBefore = 0;
    std::unique_ptr<juce::TextEditor> editor;
    bool canReorder = false;
    int dropAt = -1;                            // the gap that dragged rows would go to
    double sinceScroll = 0.0;
    juce::Point<int> rested { -1, -1 };         // where the pointer is, and for how long
    double restedFor = 0.0;
    bool showsWhole = false;                    // the text under the pointer that its column cuts off

    void keepOrder (library::Matches&) const;
    void rest (juce::Point<int>);
    void paintWhole (juce::Graphics&);
    juce::String cutText (juce::Point<int>, juce::Rectangle<int>& cell) const;

    Marks readMarks() const;
    void setHovered (int);
    void scrollTo (double, double seconds);
    void showRow (int);
    std::optional<ColumnLayout::Place> columnAt (int x) const;
    std::optional<ColumnId> edgeAt (juce::Point<int>) const;
    void paintHeader (juce::Graphics&) const;
    void paintRow (juce::Graphics&, int row);
    void paintCell (juce::Graphics&, const Track&, ColumnId, juce::Rectangle<int>, bool isPlayed);
    void paintState (juce::Graphics&, const Track&, juce::Rectangle<int>) const;
    void openHeaderMenu();
    void openRowMenu (int row, juce::Point<int>);
    void beginTrackDrag (const juce::MouseEvent&);
    void scrollBarMoved (juce::ScrollBar*, double start) override;
    /** Whole rows only: one that is cut in half at the bottom looks like a mistake. */
    int rowsHeight() const                      { return juce::jmax (0, getHeight() / size::tableRow - 1) * size::tableRow; }
};
}
