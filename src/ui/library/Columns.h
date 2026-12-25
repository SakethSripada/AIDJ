#pragma once

#include "library/Library.h"
#include "ui/theme/Text.h"
#include <optional>
#include <vector>

namespace spritz::ui
{
enum class ColumnId { state, preview, title, artist, bpm, key, time, energy, album, genre, rating, plays, added, comment, color, label, year };

/** What a column of the track table is, however wide it was made. */
struct ColumnInfo
{
    ColumnId id;
    const char* name;
    int width;                                  // 0: shares what the others leave
    float share = 0.0f;
    bool isRight = false, isShownFirst = false, canBeEdited = false;
    std::optional<library::SortBy> sort = std::nullopt;
};

/** In the order in which they stand. */
const std::vector<ColumnInfo>& allColumns();
const ColumnInfo& infoFor (ColumnId);

/** The columns that are shown, and where they are. */
class ColumnLayout
{
public:
    ColumnLayout();

    struct Place { ColumnId id; int left, width; };
    const std::vector<Place>& places() const    { return current; }
    std::optional<Place> placeOf (ColumnId) const;

    void setWidth (int whole);
    bool isShown (ColumnId id) const            { return shown[(std::size_t) id]; }
    void setShown (ColumnId, bool);
    void resize (ColumnId, int width);          // 0 for the usual width

    /** Which are shown and how wide, as text for a settings file. */
    juce::String save() const;
    void restore (const juce::String&);

private:
    int whole = 0;
    std::vector<bool> shown;
    std::vector<int> widths;
    std::vector<Place> current;

    void update();
};

/** What stands in a cell. Previews, ratings and the like are drawn and have none. */
juce::String cellText (const Track&, ColumnId);
/** The track after its cell was written over. */
Track withCellText (const Track&, ColumnId, const juce::String&);
}
