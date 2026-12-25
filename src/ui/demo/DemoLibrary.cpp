#include "DemoSource.h"
#include <juce_core/juce_core.h>
#include <numeric>

// Search and crates of the demonstration. Only plain words are understood; the real language is in library::.
namespace spritz::ui
{
using library::SortBy;

namespace
{
int order (const Track& a, const Track& b, SortBy by)
{
    const auto text = [] (const std::string& x, const std::string& y) { return juce::String (x).compareNatural (juce::String (y)); };
    const auto number = [] (auto x, auto y) { return x < y ? -1 : y < x ? 1 : 0; };
    const auto key = [] (const Track& t) { return t.analysis != nullptr && t.analysis->key ? t.analysis->key->wheelNumber() * 2 + (t.analysis->key->isMinor ? 0 : 1) : 0; };

    switch (by)
    {
        case SortBy::artist:        return text (a.artist, b.artist);
        case SortBy::bpm:           return number (a.fileBpm, b.fileBpm);
        case SortBy::key:           return number (key (a), key (b));
        case SortBy::energy:        return number (a.analysis->energy, b.analysis->energy);
        case SortBy::duration:      return number (a.seconds, b.seconds);
        case SortBy::added:         return number (a.addedAt, b.addedAt);
        case SortBy::plays:         return number (a.playCount, b.playCount);
        case SortBy::rating:        return number (a.rating, b.rating);
        case SortBy::position:
        case SortBy::fit:
        case SortBy::lastPlayed:    return 0;
        case SortBy::title:         break;
    }
    return text (a.title, b.title);
}
}

void DemoSource::search (const library::Query& q, std::function<void (library::Matches)> done)
{
    note ("search " + q.text);
    std::vector<TrackRef> found;
    const auto add = [&] (const TrackRef& t)
    {
        const auto text = juce::String (t->title + " " + t->artist + " " + t->album + " " + t->genre);
        for (auto& word : juce::StringArray::fromTokens (juce::String (q.text), " ", "")) if (! text.containsIgnoreCase (word)) return;
        found.push_back (t);
    };

    if (q.crate)
    {
        for (const auto id : contents[*q.crate]) if (const auto t = track (id)) add (t);
    }
    else for (auto& t : collection) if (removed.count (t->id) == 0) add (t);

    if (const auto after = q.after ? track (*q.after) : nullptr; q.sort == library::SortBy::fit && after != nullptr)
    {
        // Only a rough idea of it. The library itself also looks at energy and vocals.
        const auto distance = [&] (const Track& t)
        {
            const bool fits = t.analysis->key && after->analysis->key && isCompatible (*t.analysis->key, *after->analysis->key);
            return (fits ? 0.0 : 20.0) + std::abs (t.analysis->grid.bpm() - after->analysis->grid.bpm());
        };
        std::erase (found, after);
        std::stable_sort (found.begin(), found.end(), [&] (auto& a, auto& b) { return distance (*a) < distance (*b); });
    }
    else std::stable_sort (found.begin(), found.end(), [&] (auto& a, auto& b) { const int o = order (*a, *b, q.sort); return q.descending ? o > 0 : o < 0; });

    library::Matches matches;
    matches.total = (int) found.size();
    for (auto& t : found) matches.items.push_back ({ t, 0.0f, {} });
    done (std::move (matches));
}

void DemoSource::remember (std::string change)      { history.push_back ({ collection, shelves, contents, removed, std::move (change) }); }

void DemoSource::undoInLibrary (std::function<void (std::string)> done)
{
    note ("undoInLibrary");
    if (history.empty()) return done ({});
    const auto before = std::move (history.back());
    history.pop_back();
    collection = before.collection;
    shelves = before.shelves;
    contents = before.contents;
    removed = before.removed;
    for (auto& s : statuses) if (s.track != nullptr) s.track = track (s.track->id);
    ++version;
    done (before.change);
}

void DemoSource::count (library::CrateId id)
{
    for (auto& s : shelves) if (s.id == id) s.trackCount = (int) contents[id].size();
    ++version;
}

void DemoSource::createCrate (const library::Crate& c, std::function<void (library::CrateId)> done)
{
    remember ("made " + c.name);
    auto made = c;
    made.id = std::accumulate (shelves.begin(), shelves.end(), library::CrateId (0), [] (auto most, auto& s) { return std::max (most, s.id); }) + 1;
    made.position = (int) shelves.size();
    note ("createCrate " + c.name);
    shelves.push_back (made);
    ++version;
    if (done) done (made.id);
}

void DemoSource::updateCrate (const library::Crate& c)
{
    note ("updateCrate " + c.name);
    remember ("changed " + c.name);
    for (auto& s : shelves) if (s.id == c.id) s = c;
    ++version;
}

void DemoSource::removeCrate (library::CrateId id)
{
    note ("removeCrate");
    const auto it = std::find_if (shelves.begin(), shelves.end(), [id] (auto& c) { return c.id == id; });
    if (it == shelves.end()) return;
    remember ("deleted " + it->name);
    std::erase_if (shelves, [id] (auto& c) { return c.id == id || c.parent == id; });
    ++version;
}

void DemoSource::addToCrate (library::CrateId id, const std::vector<TrackId>& tracks, int position)
{
    note ("addToCrate " + std::to_string (id));
    remember ("added tracks");
    auto& in = contents[id];
    in.insert (position < 0 || position > (int) in.size() ? in.end() : in.begin() + position, tracks.begin(), tracks.end());
    count (id);
}

void DemoSource::removeFromCrate (library::CrateId id, const std::vector<int>& positions)
{
    note ("removeFromCrate " + std::to_string (id));
    remember ("took tracks out");
    auto& in = contents[id];
    auto sorted = positions;
    std::sort (sorted.rbegin(), sorted.rend());
    for (const int p : sorted) if (p >= 0 && p < (int) in.size()) in.erase (in.begin() + p);
    count (id);
}

void DemoSource::moveInCrate (library::CrateId id, const std::vector<int>& positions, int to)
{
    note ("moveInCrate " + std::to_string (id) + " to " + std::to_string (to));
    remember ("moved tracks");
    auto& in = contents[id];
    std::vector<TrackId> moving, rest;
    int gap = to;
    for (int i = 0; i < (int) in.size(); ++i)
    {
        const bool isMoved = std::find (positions.begin(), positions.end(), i) != positions.end();
        (isMoved ? moving : rest).push_back (in[(std::size_t) i]);
        if (isMoved && i < to) --gap;
    }
    rest.insert (rest.begin() + juce::jlimit (0, (int) rest.size(), gap), moving.begin(), moving.end());
    in = std::move (rest);
    ++version;
}

void DemoSource::replace (const Track& t)
{
    auto changed = std::make_shared<Track> (t);
    collection[(std::size_t) t.id - 1] = changed;
    for (auto& s : statuses) if (s.track != nullptr && s.track->id == t.id) s.track = changed;
    ++version;
}

void DemoSource::updateTrack (const Track& t)
{
    note ("updateTrack " + std::to_string (t.id));
    if (track (t.id) == nullptr) return;
    remember ("changed " + t.title);
    replace (t);
}

void DemoSource::setGrid (TrackId id, const BeatGrid& grid)
{
    note ("setGrid " + std::to_string (id));
    const auto before = track (id);
    if (before == nullptr || before->analysis == nullptr) return;
    remember ("changed the grid of " + before->title);
    auto analysis = std::make_shared<TrackAnalysis> (*before->analysis);
    analysis->grid = grid;
    auto changed = *before;
    changed.analysis = std::move (analysis);
    replace (changed);
    for (int d = 0; d < engine::maxDecks; ++d)
        if (auto& deck = now.decks[(std::size_t) d]; deck.isLoaded && (TrackId) deck.track == id) deck.beat = grid.beatAt (deck.sourceSeconds);
}

void DemoSource::removeTracks (const std::vector<TrackId>& ids)
{
    note ("removeTracks " + std::to_string (ids.size()));
    remember (ids.size() == 1 ? "removed a track" : "removed " + std::to_string (ids.size()) + " tracks");
    removed.insert (ids.begin(), ids.end());
    for (auto& [id, in] : contents)
    {
        std::erase_if (in, [&] (TrackId t) { return removed.count (t) > 0; });
        count (id);
    }
}
}
