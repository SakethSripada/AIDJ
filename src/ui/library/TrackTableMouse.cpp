#include "TrackTable.h"
#include "ui/support/Format.h"
#include "ui/support/TrackDrag.h"
#include "ui/theme/Surface.h"

namespace spritz::ui
{
std::optional<ColumnLayout::Place> TrackTable::columnAt (int x) const
{
    for (auto& p : layout.places()) if (x >= p.left && x < p.left + p.width) return p;
    return {};
}

/** The column whose right edge is there, if it can be made wider. */
std::optional<ColumnId> TrackTable::edgeAt (juce::Point<int> at) const
{
    if (at.y < size::tableRow)
        for (auto& p : layout.places())
            if (std::abs (at.x - p.left - p.width) <= 3 && infoFor (p.id).width > 0) return p.id;
    return {};
}

void TrackTable::setHovered (int row)
{
    const int before = std::exchange (hovered, row);
    if (before == row) return;
    if (before >= 0) repaint (rowArea (before));
    if (row >= 0) repaint (rowArea (row));
}

void TrackTable::selectRow (int row, juce::ModifierKeys mods)
{
    if (row < 0 || row >= (int) matches.items.size()) return;
    const auto id = matches.items[(std::size_t) row].track->id;

    if (mods.isShiftDown() && anchor >= 0)
    {
        if (! mods.isCommandDown()) selection.clear();
        for (int i = juce::jmin (anchor, row); i <= juce::jmax (anchor, row); ++i) selection.insert (matches.items[(std::size_t) i].track->id);
    }
    else if (mods.isCommandDown())
    {
        if (selection.erase (id) == 0) selection.insert (id);
        anchor = row;
    }
    else
    {
        selection = { id };
        anchor = row;
    }

    current = row;
    showRow (row);
    if (marks.preview.track != 0 && marks.preview.track != id && source.previewed().track != 0) source.preview (id, previewFrom);
    repaint();
}

void TrackTable::moveSelection (int by, bool shouldExtend)
{
    if (matches.items.empty()) return;
    const int to = current < 0 ? (by > 0 ? 0 : (int) matches.items.size() - 1) : juce::jlimit (0, (int) matches.items.size() - 1, current + by);
    selectRow (to, shouldExtend ? juce::ModifierKeys (juce::ModifierKeys::shiftModifier) : juce::ModifierKeys());
}

void TrackTable::selectAll()
{
    for (auto& m : matches.items) selection.insert (m.track->id);
    repaint();
}

//==============================================================================
void TrackTable::mouseMove (const juce::MouseEvent& e)
{
    setHovered (rowAt (e.y));
    rest (e.getPosition());
    setMouseCursor (edgeAt (e.getPosition()) ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
}

void TrackTable::mouseDown (const juce::MouseEvent& e)
{
    held.press();
    rest ({ -1, -1 });
    editor.reset();
    shouldSelectOnUp = false;
    resizedColumn = e.mods.isPopupMenu() ? std::nullopt : edgeAt (e.getPosition());
    if (resizedColumn)
    {
        widthBefore = layout.placeOf (*resizedColumn)->width;
        return;
    }

    if (e.y < size::tableRow)
    {
        if (e.mods.isPopupMenu()) openHeaderMenu();
        return;
    }

    const int row = rowAt (e.y);
    if (row < 0)
    {
        selection.clear();
        current = anchor = -1;
        repaint();
        return;
    }

    const auto& track = *matches.items[(std::size_t) row].track;
    const auto column = columnAt (e.x);

    if (! e.mods.isPopupMenu() && column && column->id == ColumnId::preview)
        return source.preview (track.id, juce::jlimit (0.0, 1.0, (e.x - column->left - 4.0) / (column->width - 10.0)));

    if (! e.mods.isPopupMenu() && column && column->id == ColumnId::rating)
    {
        const int stars = juce::jlimit (1, 5, (e.x - column->left - 6) / 12 + 1);
        auto changed = track;
        changed.rating = stars == track.rating ? 0 : stars;
        return source.updateTrack (changed);
    }

    // A press on one of several chosen rows may begin a drag of all of them, so choosing waits for the release.
    if (selection.count (track.id) > 0 && ! e.mods.isShiftDown() && ! e.mods.isCommandDown()) shouldSelectOnUp = true;
    else selectRow (row, e.mods);
    if (e.mods.isPopupMenu()) openRowMenu (row, e.getPosition());
}

void TrackTable::mouseDrag (const juce::MouseEvent& e)
{
    if (! held.move (e.getDistanceFromDragStart() > size::dragThreshold)) return;
    if (resizedColumn)
    {
        layout.resize (*resizedColumn, juce::jmax (1, widthBefore + e.getDistanceFromDragStartX()));
        repaint();
        return;
    }
    if (rowAt (e.getMouseDownY()) >= 0 && ! e.mods.isPopupMenu() && ! selection.empty()) beginTrackDrag (e);
}

void TrackTable::beginTrackDrag (const juce::MouseEvent& e)
{
    shouldSelectOnUp = false;
    const auto ids = selected();
    const auto track = source.track (ids.front());
    if (track == nullptr) return;

    TrackDrag { ids }.begin (*this, e, ids.size() == 1 ? cellText (*track, ColumnId::title) : countText ((int) ids.size(), "track", "tracks"),
                             ids.size() == 1 ? cellText (*track, ColumnId::bpm) : juce::String());
}

void TrackTable::mouseUp (const juce::MouseEvent& e)
{
    const bool wasClick = held.release() == HeldDrag::End::click;
    if (std::exchange (resizedColumn, std::nullopt) || ! wasClick || e.mods.isPopupMenu()) return;
    if (shouldSelectOnUp) return selectRow (rowAt (e.y));
    if (e.getMouseDownY() >= size::tableRow) return;

    // A click on a name sorts by it, a second one the other way round.
    const auto column = columnAt (e.x);
    if (! column || ! infoFor (column->id).sort || ! onSort) return;
    const auto by = *infoFor (column->id).sort;
    onSort (by, by == sort && ! isDescending);
}

void TrackTable::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (const auto edge = edgeAt (e.getPosition()))
    {
        layout.resize (*edge, 0);
        return repaint();
    }
    const int row = rowAt (e.y);
    const auto column = columnAt (e.x);
    if (row >= 0 && onLoad && column && column->id != ColumnId::preview && column->id != ColumnId::rating) onLoad (matches.items[(std::size_t) row].track->id);
}

void TrackTable::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    // Trackpads send many small steps with a run-out of their own; notches of a wheel glide.
    if (wheel.isSmooth) scrollTo (scroll.value() - wheel.deltaY * 480.0, 0.0);
    else                scrollTo (scroll.target() - wheel.deltaY * 12.0 * size::tableRow, motion::time::wheel);
}

Hint TrackTable::hintAt (juce::Point<int> at, juce::ModifierKeys)
{
    const auto column = columnAt (at.x);
    if (at.y < size::tableRow)
    {
        if (edgeAt (at)) return { "Width of the column", { { "Drag", "Change" }, { "Double click", "Usual width" } } };
        if (column && infoFor (column->id).sort) return { infoFor (column->id).name, { { "Click", "Sort" }, { "Right click", "Choose columns" } } };
        return { "Columns", { { "Right click", "Choose columns" } } };
    }

    const int row = rowAt (at.y);
    if (row < 0) return { "Tracks", {} };
    const auto& track = *matches.items[(std::size_t) row].track;
    const auto name = cellText (track, ColumnId::title) + (track.artist.empty() ? juce::String() : ", " + juce::String (track.artist));
    if (track.isMissing) return { name + ": its file isn't there any more", {} };
    if (column && column->id == ColumnId::preview) return { name, { { "Click", "Hear it from there in the headphones" } } };
    return { name, { { "Double click", "Load where it is free" }, { "Drag", "To a deck, a crate or the set" }, { "Right click", "More" } } };
}
}
