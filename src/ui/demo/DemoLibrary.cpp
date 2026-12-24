#include "DemoSource.h"
#include <juce_core/juce_core.h>
#include <numeric>

// Search and crates of the demonstration. Only plain words are understood; the real language is in library::.
namespace aidj::ui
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
    else for (auto& t : collection) add (t);

    std::stable_sort (found.begin(), found.end(), [&] (auto& a, auto& b) { const int o = order (*a, *b, q.sort); return q.descending ? o > 0 : o < 0; });

    library::Matches matches;
    matches.total = (int) found.size();
    for (auto& t : found) matches.items.push_back ({ t });
    done (std::move (matches));
}

void DemoSource::createCrate (const library::Crate& c, std::function<void (library::CrateId)> done)
{
    auto made = c;
    made.id = std::accumulate (shelves.begin(), shelves.end(), library::CrateId (0), [] (auto most, auto& s) { return std::max (most, s.id); }) + 1;
    note ("createCrate " + c.name);
    shelves.push_back (made);
    ++version;
    if (done) done (made.id);
}

void DemoSource::updateCrate (const library::Crate& c)
{
    note ("updateCrate " + c.name);
    for (auto& s : shelves) if (s.id == c.id) s = c;
    ++version;
}

void DemoSource::removeCrate (library::CrateId id)
{
    note ("removeCrate");
    std::erase_if (shelves, [id] (auto& c) { return c.id == id; });
    ++version;
}

void DemoSource::addToCrate (library::CrateId id, const std::vector<TrackId>& tracks, int position)
{
    note ("addToCrate " + std::to_string (id));
    auto& in = contents[id];
    in.insert (position < 0 || position > (int) in.size() ? in.end() : in.begin() + position, tracks.begin(), tracks.end());
    for (auto& s : shelves) if (s.id == id) s.trackCount = (int) in.size();
    ++version;
}

void DemoSource::removeFromCrate (library::CrateId id, const std::vector<int>& positions)
{
    note ("removeFromCrate " + std::to_string (id));
    auto& in = contents[id];
    auto sorted = positions;
    std::sort (sorted.rbegin(), sorted.rend());
    for (const int p : sorted) if (p >= 0 && p < (int) in.size()) in.erase (in.begin() + p);
    ++version;
}

void DemoSource::updateTrack (const Track& t)
{
    note ("updateTrack " + std::to_string (t.id));
    if (track (t.id) == nullptr) return;
    auto changed = std::make_shared<Track> (t);
    collection[(std::size_t) t.id - 1] = changed;
    for (auto& s : statuses) if (s.track != nullptr && s.track->id == t.id) s.track = changed;
    ++version;
}

void DemoSource::removeTracks (const std::vector<TrackId>& ids)
{
    note ("removeTracks " + std::to_string (ids.size()));
    for (auto& [id, in] : contents) std::erase_if (in, [&] (TrackId t) { return std::find (ids.begin(), ids.end(), t) != ids.end(); });
    ++version;
}
}
