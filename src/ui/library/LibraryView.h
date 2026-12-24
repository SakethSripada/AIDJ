#pragma once

#include "ui/controls/EmptyState.h"
#include "ui/controls/SearchField.h"
#include "ui/library/CrateTree.h"
#include "ui/library/TrackTable.h"

namespace aidj::ui
{
/** Crates, search and tracks. */
class LibraryView final : public juce::Component, public HintSource, public juce::FileDragAndDropTarget
{
public:
    LibraryView (Source&, const PlannedMoves&);

    std::function<void (TrackId)> onLoad;                       // where it is free
    std::function<void (int deck, TrackId)> onLoadTo;
    std::function<void (const std::vector<TrackId>&, bool isNext)> onAddToSet;
    std::function<void()> onAddFolder;

    TrackTable& table()                         { return tracks; }
    CrateTree& crates()                         { return tree; }
    juce::TextEditor& searchField()             { return search; }
    void focusSearch();
    void removeSelected();                      // from the crate that is open, never from the library
    void setTreeWidth (int);

    void frame (double sinceLast);
    void paint (juce::Graphics&) override;
    void resized() override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override     { return true; }
    void fileDragEnter (const juce::StringArray&, int, int) override    { isFileDropTarget = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override               { isFileDropTarget = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;
    void paintOverChildren (juce::Graphics&) override;

private:
    Source& source;
    CrateTree tree;
    SearchField search { "Search", "Search" };
    Button fits { "Fits what plays", Icon::none, "Fits what plays", Button::Face::solid };
    Button add { "Add music", Icon::plus, "Add music", Button::Face::ghost };
    TrackTable tracks;
    EmptyState empty;
    juce::String notice;
    library::SortBy sort = library::SortBy::title;
    bool isDescending = false, isFileDropTarget = false;
    int treeWidth = 180, total = 0, version = -1;
    TrackId fitsAfter = 0;
    std::uint64_t asked = 0;

    void ask (bool shouldKeepPlace);
    TrackId soundingTrack() const;
    void fillMenu (juce::PopupMenu&, const std::vector<TrackId>&);
};
}
