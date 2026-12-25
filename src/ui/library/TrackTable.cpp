#include "TrackTable.h"
#include "ui/support/Format.h"
#include "ui/theme/Surface.h"
#include <cmath>

namespace spritz::ui
{
namespace { constexpr int cellInset = 8, barWidth = 12; }

TrackTable::TrackTable (Source& s, const PlannedMoves& m) : source (s), moves (m), previews (s)
{
    setOpaque (true);
    setTitle ("Tracks");
    addAndMakeVisible (scrollBar);
    scrollBar.setAutoHide (true);
    scrollBar.addListener (this);
}

TrackTable::~TrackTable()       { scrollBar.removeListener (this); }

void TrackTable::show (library::Matches m, bool shouldKeepPlace)
{
    const auto before = current >= 0 && current < (int) matches.items.size() ? matches.items[(std::size_t) current].track->id : 0;
    if (shouldKeepPlace) keepOrder (m);
    matches = std::move (m);
    current = anchor = -1;
    dropAt = -1;

    std::set<TrackId> kept;
    for (int i = 0; i < (int) matches.items.size(); ++i)
    {
        const auto id = matches.items[(std::size_t) i].track->id;
        if (selection.count (id) > 0) kept.insert (id);
        if (id == before) current = anchor = i;
    }
    selection = std::move (kept);

    if (! shouldKeepPlace) scroll.jump (0.0);
    editor.reset();
    resized();
    repaint();
}

std::vector<int> TrackTable::selectedRows() const
{
    std::vector<int> rows;
    for (int i = 0; i < (int) matches.items.size(); ++i) if (selection.count (matches.items[(std::size_t) i].track->id) > 0) rows.push_back (i);
    return rows;
}

std::vector<TrackId> TrackTable::selected() const
{
    std::vector<TrackId> ids;
    for (const int row : selectedRows()) ids.push_back (matches.items[(std::size_t) row].track->id);
    return ids;
}

//==============================================================================
TrackTable::Marks TrackTable::readMarks() const
{
    Marks m;
    const auto& now = source.snapshot();
    for (int d = 0; d < engine::maxDecks; ++d)
    {
        const auto& track = source.deck (d).track;
        if (track == nullptr) continue;
        m.loaded.push_back ({ track->id, d });
        if (now.decks[(std::size_t) d].isPlaying && track->analysis != nullptr && track->analysis->key) m.sounding.push_back (*track->analysis->key);
    }

    if (const auto* state = moves.state(); state != nullptr && state->timeline != nullptr)
        for (auto& p : state->timeline->places)
        {
            if (p.startBeat > now.beat)     m.queued.push_back (p.track);
            else if (p.endBeat < now.beat)  m.played.push_back (p.track);
        }

    m.preview = source.previewed();
    return m;
}

void TrackTable::frame (double sinceLast)
{
    if (auto now = readMarks(); ! (now == marks))
    {
        marks = std::move (now);
        repaint();
    }
    if (previews.isIncomplete()) repaint();
    if (scroll.isMoving())
    {
        scroll.step (sinceLast, 0.25);
        scrollBar.setCurrentRangeStart (scroll.value(), juce::dontSendNotification);
        repaint();
    }
    else if (const double at = scroll.value(), row = std::round (at / size::tableRow) * size::tableRow; at != row && ! scrollBar.isMouseButtonDown())
    {
        // A trackpad may stop anywhere. Once it has, the rows settle.
        if ((sinceScroll += sinceLast) > 0.12) scrollTo (row, motion::time::snap);
    }

    if (rested.x >= 0 && ! showsWhole && (restedFor += sinceLast) > 0.6)
    {
        juce::Rectangle<int> cell;
        showsWhole = cutText (rested, cell).isNotEmpty();
        if (showsWhole) repaint();
        else rested.x = -1;
    }
}

void TrackTable::resized()
{
    const int whole = (int) matches.items.size() * size::tableRow;
    scrollBar.setBounds (getWidth() - barWidth, size::tableRow, barWidth, juce::jmax (0, rowsHeight()));
    scrollBar.setRangeLimits (0.0, juce::jmax (whole, rowsHeight()), juce::dontSendNotification);
    scrollTo (scroll.target(), 0.0);
    scrollBar.setCurrentRange (scroll.value(), rowsHeight(), juce::dontSendNotification);
    layout.setWidth (getWidth() - barWidth);
}

void TrackTable::scrollTo (double to, double seconds)
{
    to = juce::jlimit (0.0, (double) juce::jmax (0, (int) matches.items.size() * size::tableRow - rowsHeight()), to);
    if (seconds > 0.0) to = std::round (to / size::tableRow) * size::tableRow;
    sinceScroll = 0.0;
    rest ({ -1, -1 });
    if (seconds > 0.0) scroll.to (to, seconds); else scroll.jump (to);
    scrollBar.setCurrentRangeStart (scroll.value(), juce::dontSendNotification);
    if (editor != nullptr && scroll.isMoving()) editor.reset();
    repaint();
}

void TrackTable::scrollBarMoved (juce::ScrollBar*, double start)     { scroll.jump (start); sinceScroll = 0.0; repaint(); }

void TrackTable::showRow (int row)
{
    const double top = row * size::tableRow, bottom = top + size::tableRow, at = scroll.target();
    if (top < at)                       scrollTo (top, motion::time::snap);
    else if (bottom > at + rowsHeight()) scrollTo (bottom - rowsHeight(), motion::time::snap);
}

juce::Rectangle<int> TrackTable::rowArea (int row) const    { return { 0, size::tableRow + row * size::tableRow - juce::roundToInt (scroll.value()), getWidth(), size::tableRow }; }

int TrackTable::rowAt (int y) const
{
    if (y < size::tableRow) return -1;
    const int row = (y - size::tableRow + juce::roundToInt (scroll.value())) / size::tableRow;
    return row < (int) matches.items.size() ? row : -1;
}

//==============================================================================
void TrackTable::paint (juce::Graphics& g)
{
    g.fillAll (color::canvas);
    previews.beginPaint();

    {
        const juce::Graphics::ScopedSaveState saved (g);
        const auto rows = getLocalBounds().withTrimmedTop (size::tableRow).withHeight (rowsHeight());
        if (g.reduceClipRegion (rows))
        {
            const auto clip = g.getClipBounds();
            const int offset = juce::roundToInt (scroll.value());
            const int first = juce::jmax (0, (clip.getY() - size::tableRow + offset) / size::tableRow);
            for (int row = first; row < (int) matches.items.size() && rowArea (row).getY() < clip.getBottom(); ++row) paintRow (g, row);
        }
    }

    paintHeader (g);
    if (dropAt >= 0)
    {
        g.setColour (color::on);
        g.fillRect (0, juce::jlimit (size::tableRow, size::tableRow + rowsHeight() - 2, rowArea (dropAt).getY() - 1), getWidth() - barWidth, 2);
    }
    if (showsWhole) paintWhole (g);
}

void TrackTable::paintHeader (juce::Graphics& g) const
{
    const PixelGrid grid (g);
    const juce::Rectangle<int> area (getWidth(), size::tableRow);
    g.setColour (color::grouped);
    g.fillRect (area);

    for (auto& p : layout.places())
    {
        const auto& info = infoFor (p.id);
        const auto cell = area.withX (p.left).withWidth (p.width).reduced (cellInset, 0).withTrimmedRight (p.id == ColumnId::preview ? -4 : 0);
        const bool isSorted = info.sort && *info.sort == sort;
        g.setColour (isSorted ? color::text : color::text3);

        // The arrow takes the free side, so that the name stays above its numbers.
        const int arrow = isSorted ? 10 : 0, name = juce::roundToInt (textWidth (info.name, TextStyle::label)) + 1;
        drawText (g, info.name, TextStyle::label, info.isRight ? cell : cell.withTrimmedRight (arrow), info.isRight ? juce::Justification::centredRight : juce::Justification::centredLeft);
        if (! isSorted) continue;
        const float x = info.isRight ? (float) (cell.getRight() - name - 6) : (float) (cell.getX() + juce::jmin (name, cell.getWidth() - arrow) + 7), y = (float) area.getCentreY();
        juce::Path tip;
        tip.addTriangle (x - 3.0f, y + (isDescending ? -1.5f : 1.5f), x + 3.0f, y + (isDescending ? -1.5f : 1.5f), x, y + (isDescending ? 2.0f : -2.0f));
        g.fillPath (tip);
    }

    g.setColour (color::line);
    g.fillRect (grid.across (0.0f, (float) area.getBottom() - 1.0f, (float) getWidth()));
}

void TrackTable::paintRow (juce::Graphics& g, int row)
{
    const auto area = rowArea (row);
    const auto& track = *matches.items[(std::size_t) row].track;
    const bool isSelected = selection.count (track.id) > 0;
    const auto behind = isSelected ? color::row : hovered == row ? color::rowHover : row % 2 != 0 ? color::canvasOdd : color::canvas;
    g.setColour (behind);
    g.fillRect (area);

    const bool isPlayed = std::find (marks.played.begin(), marks.played.end(), track.id) != marks.played.end();
    for (auto& p : layout.places())
    {
        const auto cell = area.withX (p.left).withWidth (p.width);
        if (p.id != ColumnId::preview) { paintCell (g, track, p.id, cell.reduced (cellInset, 0), isPlayed); continue; }

        const PixelGrid grid (g);
        const auto place = grid.snapped (cell.withTrimmedLeft (4).withTrimmedRight (6).reduced (0, 3).toFloat());
        if (const auto wave = previews.find (g, track.id, grid.count (place.getWidth()), grid.count (place.getHeight()), behind); wave.isValid())
            copyImage (g, grid, wave, place.getPosition());

        if (marks.preview.track != track.id) continue;
        g.setColour (color::playhead);
        g.fillRect (grid.x (place.getX() + place.getWidth() * (float) marks.preview.at), place.getY() - 1.0f, 1.5f, place.getHeight() + 2.0f);
    }
}

void TrackTable::paintState (juce::Graphics& g, const Track& track, juce::Rectangle<int> cell) const
{
    for (auto& [id, d] : marks.loaded)
        if (id == track.id)
        {
            const auto chip = juce::Rectangle<int> (14, 14).withCentre (cell.getCentre());
            fillRounded (g, chip.toFloat(), color::deck[(std::size_t) d], 2.0f);
            g.setColour (color::ink);
            return drawText (g, juce::String (d + 1), TextStyle::smallStrong, chip, juce::Justification::centred);
        }

    if (std::find (marks.queued.begin(), marks.queued.end(), track.id) != marks.queued.end()) return drawDot (g, cell.getCentre().toFloat(), 7.0f, color::agent);
    if (! track.isMissing) return;
    g.setColour (color::warning);
    drawText (g, "!", TextStyle::strong, cell, juce::Justification::centred);
}

void TrackTable::paintCell (juce::Graphics& g, const Track& track, ColumnId id, juce::Rectangle<int> cell, bool isPlayed)
{
    const auto quiet = isPlayed ? color::textOff : color::text2;
    switch (id)
    {
        case ColumnId::state:   return paintState (g, track, cell.expanded (cellInset, 0));

        case ColumnId::title:
            g.setColour (isPlayed ? color::text3 : track.isMissing ? color::textOff : color::text);
            return drawText (g, cellText (track, id), TextStyle::body, cell);

        case ColumnId::key:
        {
            const auto key = track.analysis != nullptr ? track.analysis->key : std::nullopt;
            const bool fits = key && std::any_of (marks.sounding.begin(), marks.sounding.end(), [&] (auto& k) { return isCompatible (k, *key); });
            g.setColour (fits ? color::text : marks.sounding.empty() ? color::text2 : color::text3);
            return drawText (g, cellText (track, id), fits ? TextStyle::strong : TextStyle::body, cell);
        }

        case ColumnId::energy:
        {
            if (track.analysis == nullptr) return;
            const auto rail = cell.withSizeKeepingCentre (cell.getWidth(), 4).toFloat();
            g.setColour (color::deep);
            g.fillRect (rail);
            g.setColour (isPlayed ? color::textOff : color::rail);
            return g.fillRect (rail.withWidth (std::round (rail.getWidth() * track.analysis->energy / 10.0f)));
        }

        case ColumnId::rating:
            for (int i = 0; i < 5; ++i)
                drawDot (g, { (float) cell.getX() + 4.0f + (float) i * 12.0f, (float) cell.getCentreY() }, i < track.rating ? 7.0f : 3.0f, i < track.rating ? color::on : color::textOff);
            return;

        case ColumnId::color:
            if (track.color != 0) fillRounded (g, cell.withSizeKeepingCentre (14, 10).toFloat(), juce::Colour (0xff000000u | track.color), 2.0f);
            return;

        case ColumnId::preview: return;
        default:                break;
    }

    g.setColour (id == ColumnId::bpm && ! isPlayed ? color::text : quiet);
    drawText (g, cellText (track, id), TextStyle::body, cell, infoFor (id).isRight ? juce::Justification::centredRight : juce::Justification::centredLeft);
}
}
