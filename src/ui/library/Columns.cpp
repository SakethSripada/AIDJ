#include "Columns.h"
#include "ui/support/Format.h"
#include <algorithm>

namespace spritz::ui
{
using library::SortBy;

const std::vector<ColumnInfo>& allColumns()
{
    static const std::vector<ColumnInfo> columns {
        { ColumnId::state, "", 30, 0.0f, false, true },
        { ColumnId::preview, "Preview", 116, 0.0f, false, true },
        { ColumnId::title, "Title", 0, 0.42f, false, true, true, SortBy::title },
        { ColumnId::artist, "Artist", 0, 0.32f, false, true, true, SortBy::artist },
        { ColumnId::album, "Album", 0, 0.26f, false, false, true },
        { ColumnId::genre, "Genre", 100, 0.0f, false, false, true },
        { ColumnId::bpm, "BPM", 52, 0.0f, true, true, false, SortBy::bpm },
        { ColumnId::key, "Key", 44, 0.0f, false, true, false, SortBy::key },
        { ColumnId::time, "Time", 48, 0.0f, true, true, false, SortBy::duration },
        { ColumnId::energy, "Energy", 62, 0.0f, false, true, false, SortBy::energy },
        { ColumnId::rating, "Rating", 72, 0.0f, false, false, false, SortBy::rating },
        { ColumnId::plays, "Plays", 46, 0.0f, true, false, false, SortBy::plays },
        { ColumnId::added, "Added", 80, 0.0f, true, false, false, SortBy::added },
        { ColumnId::comment, "Comment", 0, 0.24f, false, false, true },
        { ColumnId::color, "Color", 44 },
        { ColumnId::label, "Label", 100, 0.0f, false, false, true },
        { ColumnId::year, "Year", 44, 0.0f, true },
    };
    return columns;
}

const ColumnInfo& infoFor (ColumnId id)
{
    return *std::find_if (allColumns().begin(), allColumns().end(), [id] (auto& c) { return c.id == id; });
}

ColumnLayout::ColumnLayout() : shown (allColumns().size()), widths (allColumns().size())
{
    for (auto& c : allColumns())
    {
        shown[(std::size_t) c.id] = c.isShownFirst;
        widths[(std::size_t) c.id] = c.width;
    }
}

void ColumnLayout::setWidth (int w)
{
    whole = w;
    update();
}

void ColumnLayout::setShown (ColumnId id, bool s)
{
    if (id == ColumnId::title) return;          // a table of tracks without their titles is of no use
    shown[(std::size_t) id] = s;
    update();
}

void ColumnLayout::resize (ColumnId id, int width)
{
    if (infoFor (id).width == 0) return;
    widths[(std::size_t) id] = width == 0 ? infoFor (id).width : juce::jlimit (28, 400, width);
    update();
}

void ColumnLayout::update()
{
    int fixed = 0;
    float shares = 0.0f;
    for (auto& c : allColumns())
        if (isShown (c.id)) { fixed += widths[(std::size_t) c.id]; shares += c.share; }

    const int rest = juce::jmax (120, whole - fixed);
    current.clear();
    int left = 0;
    float used = 0.0f;
    for (auto& c : allColumns())
    {
        if (! isShown (c.id)) continue;
        int width = widths[(std::size_t) c.id];
        if (c.width == 0)
        {
            // Edges are rounded and not widths, so that the last column ends where the table does.
            const int from = juce::roundToInt ((float) rest * used / shares);
            used += c.share;
            width = juce::roundToInt ((float) rest * used / shares) - from;
        }
        current.push_back ({ c.id, left, width });
        left += width;
    }
}

juce::String ColumnLayout::save() const
{
    // By name, so that a file from another version still means the same.
    juce::StringArray parts;
    for (auto& c : allColumns())
        if (c.id != ColumnId::state) parts.add (juce::String (c.name) + (isShown (c.id) ? "=" : "=-") + juce::String (widths[(std::size_t) c.id]));
    return parts.joinIntoString (" ");
}

void ColumnLayout::restore (const juce::String& text)
{
    for (auto& part : juce::StringArray::fromTokens (text, " ", ""))
        for (auto& c : allColumns())
        {
            if (c.id == ColumnId::state || part.upToFirstOccurrenceOf ("=", false, false) != c.name) continue;
            const auto value = part.fromFirstOccurrenceOf ("=", false, false);
            shown[(std::size_t) c.id] = ! value.startsWithChar ('-') || c.id == ColumnId::title;
            if (c.width > 0) widths[(std::size_t) c.id] = juce::jlimit (28, 400, value.trimCharactersAtStart ("-").getIntValue());
        }
    update();
}

std::optional<ColumnLayout::Place> ColumnLayout::placeOf (ColumnId id) const
{
    for (auto& p : current) if (p.id == id) return p;
    return {};
}

juce::String cellText (const Track& t, ColumnId id)
{
    const auto count = [] (int n) { return n > 0 ? juce::String (n) : juce::String(); };
    switch (id)
    {
        case ColumnId::title:       return t.title.empty() ? juce::File::createFileWithoutCheckingPath (juce::String (t.path)).getFileNameWithoutExtension() : juce::String (t.title);
        case ColumnId::artist:      return juce::String (t.artist);
        case ColumnId::album:       return juce::String (t.album);
        case ColumnId::genre:       return juce::String (t.genre);
        case ColumnId::comment:     return juce::String (t.comment);
        case ColumnId::label:       return juce::String (t.label);
        case ColumnId::bpm:         return bpmText (t.analysis != nullptr && t.analysis->grid.isValid() ? t.analysis->grid.bpm() : t.fileBpm);
        case ColumnId::key:         return t.analysis != nullptr && t.analysis->key ? juce::String (t.analysis->key->camelot()) : juce::String (t.fileKey);
        case ColumnId::time:        return timeText (t.seconds);
        case ColumnId::plays:       return count (t.playCount);
        case ColumnId::year:        return count (t.year);
        case ColumnId::added:       return t.addedAt > 0 ? juce::Time (t.addedAt * 1000).formatted ("%Y-%m-%d") : juce::String();
        case ColumnId::state:
        case ColumnId::preview:
        case ColumnId::energy:
        case ColumnId::rating:
        case ColumnId::color:       break;
    }
    return {};
}

Track withCellText (const Track& track, ColumnId id, const juce::String& text)
{
    auto t = track;
    const auto value = text.trim().toStdString();
    switch (id)
    {
        case ColumnId::title:       if (! value.empty()) t.title = value; break;
        case ColumnId::artist:      t.artist = value; break;
        case ColumnId::album:       t.album = value; break;
        case ColumnId::genre:       t.genre = value; break;
        case ColumnId::comment:     t.comment = value; break;
        case ColumnId::label:       t.label = value; break;
        default:                    break;
    }
    return t;
}
}
