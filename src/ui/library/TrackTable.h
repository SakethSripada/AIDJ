#pragma once

#include "ui/Source.h"
#include "ui/library/Columns.h"
#include "ui/library/WavePreviews.h"
#include "ui/plan/PlannedMoves.h"
#include "ui/support/HeldDrag.h"
#include "ui/support/Hint.h"
#include "ui/support/Motion.h"
#include <set>

namespace aidj::ui
{
/** The list of tracks. It draws the rows that are in view and keeps nothing for the others, so a library of a
    hundred thousand is as quick as one of ten. */
class TrackTable final : public juce::Component, public HintSource, private juce::ScrollBar::Listener
{
public:
    TrackTable (Source&, const PlannedMoves&);
    ~TrackTable() override;

    void show (library::Matches, bool shouldKeepPlace);
    const std::vector<library::Match>& items() const    { return matches.items; }

    std::function<void (library::SortBy, bool descending)> onSort;
    std::function<void (TrackId)> onLoad;
    /** Adds what can be done with these tracks to a menu. */
    std::function<void (juce::PopupMenu&, const std::vector<TrackId>&)> onMenu;

    std::vector<TrackId> selected() const;              // in the order of the rows
    std::vector<int> selectedRows() const;
    void selectRow (int row, juce::ModifierKeys = {});
    void moveSelection (int by, bool shouldExtend);
    void selectAll();
    int focusedRow() const                              { return current; }
    void rename (int row, ColumnId);
    void setSort (library::SortBy s, bool d)            { sort = s; isDescending = d; repaint(); }
    ColumnLayout& columns()                             { return layout; }
    void columnsChanged()                               { resized(); repaint(); }

    void frame (double sinceLast);

    juce::Rectangle<int> rowArea (int row) const;
    int rowAt (int y) const;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override   { setHovered (-1); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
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
    int rowsHeight() const                      { return getHeight() - size::tableRow; }
};
}
