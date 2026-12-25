#include "TrackTable.h"
#include "ui/support/TrackDrag.h"
#include "ui/theme/Surface.h"
#include <cmath>
#include <unordered_map>

// Menus, names, the order of a crate, and what a list remembers.
namespace spritz::ui
{
void TrackTable::openHeaderMenu()
{
    juce::PopupMenu menu;
    for (auto& c : allColumns())
        if (c.id != ColumnId::state && c.id != ColumnId::title)
            menu.addItem (c.name, true, layout.isShown (c.id), [safe = SafePointer (this), id = c.id]
            {
                if (safe == nullptr) return;
                safe->layout.setShown (id, ! safe->layout.isShown (id));
                safe->repaint();
            });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withDeletionCheck (*this));
}

void TrackTable::openRowMenu (int row, juce::Point<int> at)
{
    juce::PopupMenu menu;
    if (onMenu) onMenu (menu, selected());

    const auto column = columnAt (at.x);
    const auto id = column && infoFor (column->id).canBeEdited ? column->id : ColumnId::title;
    menu.addSeparator();
    menu.addItem ("Edit " + juce::String (infoFor (id).name).toLowerCase(), [safe = SafePointer (this), row, id] { if (safe) safe->rename (row, id); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withDeletionCheck (*this));
}

void TrackTable::rename (int row, ColumnId id)
{
    const auto place = layout.placeOf (id);
    if (row < 0 || row >= (int) matches.items.size() || ! place) return;
    showRow (row);
    if (scroll.isMoving()) scroll.jump (scroll.target());

    const auto track = matches.items[(std::size_t) row].track;
    editor = std::make_unique<juce::TextEditor>();
    editor->setTitle (infoFor (id).name);
    editor->setFont (fontFor (TextStyle::body));
    editor->setJustification (juce::Justification::centredLeft);
    editor->setIndents (5, 0);
    editor->setText (cellText (*track, id), false);
    editor->setBounds (rowArea (row).withX (place->left + 2).withWidth (place->width - 4).reduced (0, 1));
    addAndMakeVisible (*editor);
    editor->selectAll();
    editor->grabKeyboardFocus();

    // The editor can't delete itself while it is calling.
    const auto close = [safe = SafePointer (this), track, id] (bool shouldKeep)
    {
        if (safe == nullptr || safe->editor == nullptr) return;
        const auto text = safe->editor->getText();
        safe->editor->onReturnKey = safe->editor->onFocusLost = safe->editor->onEscapeKey = nullptr;
        juce::MessageManager::callAsync ([safe] { if (safe) safe->editor.reset(); });
        if (shouldKeep && text != cellText (*track, id)) safe->source.updateTrack (withCellText (*track, id, text));
    };
    editor->onReturnKey = editor->onFocusLost = [close] { close (true); };
    editor->onEscapeKey = [close] { close (false); };
}

//==============================================================================
/** Known rows in the order that they have now, and new ones after the row that they follow in the new order. */
void TrackTable::keepOrder (library::Matches& m) const
{
    if (sort == library::SortBy::position || sort == library::SortBy::fit || sort == library::SortBy::lastPlayed) return;
    std::unordered_map<TrackId, int> before;
    for (int i = 0; i < (int) matches.items.size(); ++i) before.emplace (matches.items[(std::size_t) i].track->id, i);

    std::vector<std::pair<int, library::Match>> placed;
    placed.reserve (m.items.size());
    int last = -1;
    for (auto& item : m.items)
    {
        if (const auto known = before.find (item.track->id); known != before.end()) last = known->second;
        placed.emplace_back (last, std::move (item));
    }
    std::stable_sort (placed.begin(), placed.end(), [] (auto& a, auto& b) { return a.first < b.first; });
    for (std::size_t i = 0; i < placed.size(); ++i) m.items[i] = std::move (placed[i].second);
}

TrackTable::Memory TrackTable::memory() const
{
    return { scroll.target(), selection, current >= 0 && current < (int) matches.items.size() ? matches.items[(std::size_t) current].track->id : 0 };
}

void TrackTable::remember (const Memory& m)
{
    selection.clear();
    for (int i = 0; i < (int) matches.items.size(); ++i)
    {
        const auto id = matches.items[(std::size_t) i].track->id;
        if (m.selection.count (id) > 0) selection.insert (id);
        if (id == m.current) current = anchor = i;
    }
    scrollTo (m.scroll, 0.0);
}

void TrackTable::togglePreview()
{
    if (source.previewed().track != 0) return source.stopPreview();
    if (current >= 0 && current < (int) matches.items.size()) source.preview (matches.items[(std::size_t) current].track->id, previewFrom);
}

//==============================================================================
void TrackTable::rest (juce::Point<int> at)
{
    // It goes with the first movement, and comes again after the next rest.
    rested = at;
    restedFor = 0.0;
    if (std::exchange (showsWhole, false)) repaint();
}

/** The text of a cell that is wider than its column, and nothing for the others. */
juce::String TrackTable::cutText (juce::Point<int> at, juce::Rectangle<int>& cell) const
{
    const int row = rowAt (at.y);
    const auto column = columnAt (at.x);
    if (row < 0 || ! column) return {};
    const auto text = cellText (*matches.items[(std::size_t) row].track, column->id);
    cell = rowArea (row).withX (column->left).withWidth (column->width);
    return textWidth (text, TextStyle::body) > (float) (column->width - 16) ? text : juce::String();
}

void TrackTable::paintWhole (juce::Graphics& g)
{
    juce::Rectangle<int> cell;
    const auto text = cutText (rested, cell);
    if (text.isEmpty()) return;
    const int width = juce::jmin (getWidth() - 8, juce::roundToInt (textWidth (text, TextStyle::body)) + 18);
    const auto place = cell.withWidth (width).withX (juce::jmin (cell.getX(), getWidth() - width - 4)).toFloat();
    drawFloating (g, place, color::menu, size::radiusControl);
    g.setColour (color::text);
    drawText (g, text, TextStyle::body, place.toNearestInt().withTrimmedLeft (8));
}

//==============================================================================
bool TrackTable::isInterestedInDragSource (const SourceDetails& d)      { return canReorder && onReorder && d.sourceComponent.get() == this; }

void TrackTable::itemDragMove (const SourceDetails& d)
{
    const int y = d.localPosition.y;
    if (y < 2 * size::tableRow)             scrollTo (scroll.target() - size::tableRow, motion::time::snap);
    else if (y > getHeight() - size::tableRow) scrollTo (scroll.target() + size::tableRow, motion::time::snap);
    const int to = juce::jlimit (0, (int) matches.items.size(), juce::roundToInt ((y - size::tableRow + scroll.value()) / size::tableRow));
    if (std::exchange (dropAt, to) != to) repaint();
}

void TrackTable::itemDropped (const SourceDetails&)
{
    const int to = std::exchange (dropAt, -1);
    repaint();
    if (to >= 0 && onReorder) onReorder (selectedRows(), to);
}
}
