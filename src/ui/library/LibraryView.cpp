#include "LibraryView.h"
#include "ui/library/FilterMenu.h"
#include "ui/support/Format.h"

namespace spritz::ui
{
namespace { constexpr int barHeight = 30; }

LibraryView::LibraryView (Source& s, const PlannedMoves& moves) : source (s), tree (s), tracks (s, moves)
{
    setOpaque (true);
    setTitle ("Library");
    for (auto* c : std::initializer_list<juce::Component*> { &tree, &search, &filter, &fits, &add, &tracks }) addAndMakeVisible (c);
    addChildComponent (empty);
    addChildComponent (undo);

    search.onTextChange = [this] { searched(); };
    search.onEscapeKey = [this] { if (search.isEmpty()) giveAwayKeyboardFocus(); else { search.clear(); searched(); } };
    search.onReturnKey = [this] { tracks.selectRow (0); giveAwayKeyboardFocus(); };
    tree.onChanged = [this] (const juce::String& what) { offerUndo (what); };
    tree.onChoose = [this] (CrateTree::Choice) { openList (tree.chosen()); };
    tracks.onSort = [this] (library::SortBy by, bool descending)
    {
        sort = by;
        isDescending = descending;
        fits.setToggleState (false, juce::dontSendNotification);
        ask (false);
    };
    tracks.onLoad = [this] (TrackId id) { if (onLoad) onLoad (id); };
    tracks.onReorder = [this] (auto& rows, int to) { source.moveInCrate (tree.chosen().crate, rows, to); };
    undo.onClick = [this]
    {
        undoFor = 0.0;
        undo.setVisible (false);
        source.undoInLibrary ([safe = SafePointer (this)] (std::string what) { if (safe && safe->onSay && ! what.empty()) safe->onSay ("Undone: " + juce::String (what)); });
    };
    tracks.onMenu = [this] (auto& menu, auto& ids) { fillMenu (menu, ids); };
    filter.setHint ("Narrow the list down by tempo, key, energy, genre and more");
    filter.onClick = [this] { filters().showMenuAsync (juce::PopupMenu::Options().withTargetComponent (filter).withDeletionCheck (*this)); };
    fits.setClickingTogglesState (true);
    fits.setHint ("The tracks that follow best on what plays now: by key, tempo, energy and vocals");
    fits.onClick = [this] { ask (false); };
    add.onClick = [this] { if (onAddFolder) onAddFolder(); };
    add.setHint ("Add a folder of music. Files stay where they are");
}

TrackId LibraryView::soundingTrack() const
{
    const auto& now = source.snapshot();
    const engine::DeckState* best = nullptr;
    for (auto& d : now.decks) if (d.isPlaying && (best == nullptr || d.sourceSeconds < best->sourceSeconds)) best = &d;      // the one that came last
    return best != nullptr ? (TrackId) best->track : 0;
}

//==============================================================================
void LibraryView::keepPlace()
{
    // What a search shows is not the list itself.
    if (! wasSearching) places[{ shownList.list, shownList.crate }] = { sort, isDescending, tracks.memory() };
}

void LibraryView::openList (CrateTree::Choice list)
{
    keepPlace();
    shownList = list;
    const auto known = places.find ({ list.list, list.crate });
    using library::SortBy;
    if (known != places.end()) { sort = known->second.sort; isDescending = known->second.isDescending; }
    else
    {
        // A crate starts in its own order, and what is new or was played with the latest.
        sort = list.list == CrateTree::List::crate ? SortBy::position : list.list == CrateTree::List::added ? SortBy::added : list.list == CrateTree::List::played ? SortBy::lastPlayed : SortBy::title;
        isDescending = list.list == CrateTree::List::added || list.list == CrateTree::List::played;
    }
    ask (false, known != places.end() && search.isEmpty() ? std::optional (known->second.rows) : std::nullopt);
}

void LibraryView::searched()
{
    if (std::exchange (searchedFor, search.getText()) == search.getText()) return;
    const bool isSearching = ! search.isEmpty();
    if (isSearching && ! wasSearching) keepPlace();
    const bool isOver = std::exchange (wasSearching, isSearching) && ! isSearching;
    const auto known = places.find ({ shownList.list, shownList.crate });
    ask (false, isOver && known != places.end() ? std::optional (known->second.rows) : std::nullopt);
}

void LibraryView::offerUndo (const juce::String& what)
{
    undoText = what;
    undoFor = 8.0;
    undo.setVisible (true);
    resized();
    repaint();
}

void LibraryView::ask (bool shouldKeepPlace, std::optional<TrackTable::Memory> place)
{
    library::Query q;
    q.text = search.getText().toStdString();
    q.sort = sort;
    q.descending = isDescending;
    const auto& choice = tree.chosen();
    if (choice.list == CrateTree::List::crate)  q.crate = choice.crate;
    if (fits.getToggleState())
    {
        fitsAfter = soundingTrack();
        if (fitsAfter != 0) q.after = fitsAfter;
        q.sort = library::SortBy::fit;
        q.descending = true;
    }

    tracks.setSort (q.sort, q.descending);
    tracks.setCanReorder (q.crate && q.sort == library::SortBy::position && ! q.descending && q.text.empty() && ! tree.isSmart());
    source.search (q, [safe = SafePointer (this), number = ++asked, shouldKeepPlace, place] (library::Matches found)
    {
        // Answers may come out of order while somebody types.
        if (safe == nullptr || number != safe->asked) return;
        safe->total = found.total;
        safe->notice = found.notices.empty() ? juce::String() : juce::String (found.notices.front());
        const bool isNothing = found.items.empty();
        safe->tracks.show (std::move (found), shouldKeepPlace);
        if (place) safe->tracks.remember (*place);

        if (! isNothing) safe->empty.setVisible (false);
        else if (! safe->search.isEmpty()) safe->empty.show ("Nothing matches " + safe->search.getText().quoted());
        else if (safe->tree.chosen().list == CrateTree::List::crate) safe->empty.show ("Drag tracks here to fill this crate");
        else safe->empty.show ("Your library is empty", "Add a music folder", [safe] { if (safe && safe->onAddFolder) safe->onAddFolder(); });
        safe->repaint();
    });
}

void LibraryView::frame (double sinceLast)
{
    if (const int now = source.libraryVersion(); std::exchange (version, now) != now)
    {
        tree.update();
        ask (true);
    }
    else if (fits.getToggleState() && soundingTrack() != fitsAfter) ask (true);
    tracks.frame (sinceLast);

    if (undoFor > 0.0 && (undoFor -= sinceLast) <= 0.0)
    {
        undo.setVisible (false);
        repaint();
    }
}

void LibraryView::focusSearch()
{
    search.grabKeyboardFocus();
    search.selectAll();
}

void LibraryView::setSearch (const juce::String& text)
{
    search.setText (text, false);
    searched();
}

juce::PopupMenu LibraryView::filters()
{
    Heard heard;
    if (const auto track = soundingTrack() != 0 ? source.track (soundingTrack()) : nullptr)
    {
        heard.bpm = source.snapshot().bpm;
        if (track->analysis != nullptr) heard.key = track->analysis->key;
    }
    return filterMenu (search.getText(), heard, tracks.items(), [safe = SafePointer (this)] (const juce::String& text) { if (safe) safe->setSearch (text); });
}

void LibraryView::setTreeWidth (int w)
{
    treeWidth = w;
    resized();
}

void LibraryView::resized()
{
    auto area = getLocalBounds();
    auto left = area.removeFromLeft (treeWidth);
    add.setBounds (left.removeFromBottom (28).reduced (6, 3));
    tree.setBounds (left);
    area.removeFromLeft (size::gutter);

    auto bar = area.removeFromTop (barHeight);
    search.setBounds (bar.withTrimmedLeft (size::inset).withWidth (juce::jmin (260, bar.getWidth() / 2)).withSizeKeepingCentre (juce::jmin (260, bar.getWidth() / 2), size::fieldHeight));
    filter.setBounds (search.getRight() + size::relatedGap, bar.getY() + 5, filter.idealWidth(), size::fieldHeight);
    fits.setBounds (filter.getRight() + size::relatedGap, bar.getY() + 5, fits.idealWidth(), size::fieldHeight);
    undo.setBounds (bar.withTrimmedRight (8).removeFromRight (undo.idealWidth()).withSizeKeepingCentre (undo.idealWidth(), size::fieldHeight));
    tracks.setBounds (area);
    empty.setBounds (area.withTrimmedTop (size::tableRow));
}

void LibraryView::paint (juce::Graphics& g)
{
    g.fillAll (color::ground);
    g.setColour (color::panel);
    g.fillRect (getLocalBounds().withWidth (treeWidth));
    const auto bar = getLocalBounds().withTrimmedLeft (treeWidth + size::gutter).withHeight (barHeight);
    g.fillRect (bar);

    auto text = bar.withLeft (fits.getRight() + size::groupGap).withTrimmedRight (12);
    if (undo.isVisible())
    {
        g.setColour (color::text);
        return drawText (g, undoText, TextStyle::body, text.withRight (undo.getX() - 8), juce::Justification::centredRight);
    }
    g.setColour (notice.isNotEmpty() ? color::warning : color::text3);
    drawText (g, notice.isNotEmpty() ? notice : countText (total, "track", "tracks"), TextStyle::body, text, juce::Justification::centredRight);
}

void LibraryView::paintOverChildren (juce::Graphics& g)
{
    if (! isFileDropTarget) return;
    g.setColour (color::on);
    g.drawRect (getLocalBounds(), 2);
}

void LibraryView::filesDropped (const juce::StringArray& files, int, int)
{
    isFileDropTarget = false;
    repaint();
    std::vector<std::string> paths;
    for (auto& f : files) paths.push_back (f.toStdString());
    source.import (paths);
    if (onSay) onSay ("Reading " + countText (files.size(), "file or folder", "files and folders") + ". Tracks appear as they are found");
}

Hint LibraryView::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (search.getBounds().contains (p)) return { "Search titles, artists and more", { { "bpm=122..128 key~8A energy>=6", "Narrow it down" } } };
    return { "Library", {} };
}

// The rows may be sorted in any way, so positions come from the crate itself.
void LibraryView::removeSelected()
{
    if (tree.chosen().list != CrateTree::List::crate || tree.isSmart()) return;
    library::Query q;
    q.crate = tree.chosen().crate;
    q.sort = library::SortBy::position;
    source.search (q, [safe = SafePointer (this), chosen = tracks.selected(), crate = *q.crate] (library::Matches all)
    {
        if (safe == nullptr) return;
        std::vector<int> positions;
        for (int i = 0; i < (int) all.items.size(); ++i)
            if (std::find (chosen.begin(), chosen.end(), all.items[(std::size_t) i].track->id) != chosen.end()) positions.push_back (i);
        if (positions.empty()) return;
        safe->source.removeFromCrate (crate, positions);
        safe->offerUndo ("Took out " + countText ((int) positions.size(), "track", "tracks"));
    });
}

void LibraryView::fillMenu (juce::PopupMenu& menu, const std::vector<TrackId>& ids)
{
    if (ids.empty()) return;
    const auto safe = SafePointer (this);
    const bool isOne = ids.size() == 1;

    juce::PopupMenu decks, shelves;
    for (int d = 0; d < 4; ++d)
        decks.addItem ("Deck " + juce::String (d + 1), ! source.snapshot().decks[(std::size_t) d].isPlaying, false, [safe, d, id = ids.front()] { if (safe && safe->onLoadTo) safe->onLoadTo (d, id); });
    menu.addSubMenu ("Load to", decks, isOne);
    menu.addItem ("Play next", [safe, ids] { if (safe && safe->onAddToSet) safe->onAddToSet (ids, true); });
    menu.addItem ("Add to the end of the set", [safe, ids] { if (safe && safe->onAddToSet) safe->onAddToSet (ids, false); });
    if (isOne) if (const auto track = source.track (ids.front()))
        menu.addItem ("Ask the agent to play it", [safe, name = track->title + " by " + track->artist, id = track->id] { if (safe) safe->source.request ("Please play " + name + " (t" + std::to_string (id) + ")"); });
    menu.addSeparator();

    for (auto& c : source.crates())
        if (c.kind == library::Crate::Kind::crate) shelves.addItem (juce::String (c.name), [safe, crate = c.id, ids] { if (safe) safe->source.addToCrate (crate, ids); });
    menu.addSubMenu ("Add to crate", shelves, shelves.getNumItems() > 0);

    if (tree.chosen().list == CrateTree::List::crate && ! tree.isSmart())
        menu.addItem ("Take out of " + tree.nameOfChoice(), [safe] { if (safe) safe->removeSelected(); });

    menu.addSeparator();
    if (isOne) menu.addItem ("Track info", [safe, id = ids.front()] { if (safe && safe->onShowInfo) safe->onShowInfo (id); });
    menu.addItem ("Analyze again", [safe, ids] { if (safe) safe->source.analyze (ids); });
    menu.addItem ("Separate into stems", [safe, ids] { if (safe) safe->source.separate (ids); });
    menu.addItem ("Remove from the library", [safe, ids] 
    {
        if (safe == nullptr) return;
        safe->source.removeTracks (ids);
        safe->offerUndo ("Removed " + countText ((int) ids.size(), "track", "tracks") + ". The files stay on the disk");
    });
}
}
