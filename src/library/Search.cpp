#include "Fit.h"
#include "Folding.h"
#include "LibraryImpl.h"
#include "base/Text.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <unordered_set>

namespace spritz::library
{
namespace
{
constexpr float unknownLast = std::numeric_limits<float>::infinity();

/** What to sort by, as a number. Tracks where it isn't known come last, whichever way it is sorted. */
double sortKey (const Entry& e, SortBy sort, bool descending)
{
    const auto known = [&] (double value) { return descending ? -value : value; };
    const auto positive = [&] (double value) { return value > 0 ? known (value) : unknownLast; };
    const auto& t = *e.track;

    switch (sort)
    {
        case SortBy::bpm:           return positive (e.bpm);
        case SortBy::key:           return e.key ? known (e.key->wheelNumber() * 2 + (e.key->isMinor ? 0 : 1)) : unknownLast;
        case SortBy::energy:        return positive (e.energy);
        case SortBy::duration:      return positive (t.seconds);
        case SortBy::added:         return known ((double) t.addedAt);
        case SortBy::plays:         return known (t.playCount);
        case SortBy::rating:        return known (t.rating);
        case SortBy::lastPlayed:    return positive ((double) t.lastPlayedAt);
        case SortBy::fit: case SortBy::title: case SortBy::artist: case SortBy::position: break;
    }
    return 0;
}

struct Row { double key = 0; std::uint32_t place = 0, order = 0; float fit = 0; };

std::string agoText (std::int64_t seconds)
{
    return seconds < 5400 ? std::to_string (std::max<std::int64_t> (1, seconds / 60)) + " minutes ago" : std::to_string ((seconds + 1800) / 3600) + " hours ago";
}
}

std::vector<CrateId> Library::Impl::cratesNamed (const std::string& name) const
{
    std::vector<CrateId> result;

    for (auto& [id, entry] : catalog.crates)
    {
        auto path = folded (entry.crate.name);
        auto matches = path == name;

        if (! matches && name.find ('/') != std::string::npos)
        {
            auto parent = entry.crate.parent;
            for (std::size_t steps = 0; parent != 0 && steps < catalog.crates.size(); ++steps)
            {
                const auto folder = catalog.crates.find (parent);
                if (folder == catalog.crates.end()) break;
                path = folded (folder->second.crate.name) + "/" + path;
                parent = folder->second.crate.parent;
            }
            matches = path == name;
        }

        if (matches) result.push_back (id);
    }

    if (result.empty())
        for (auto& [id, entry] : catalog.crates)
            if (name == std::to_string (id) || name == "c" + std::to_string (id)) result.push_back (id);
    return result;
}

Library::Impl::Places Library::Impl::placesIn (CrateId id, Lookup& lookup) const
{
    const auto found = catalog.crates.find (id);
    if (found == catalog.crates.end()) return {};

    // Rules can refer to each other in a circle by mistake. Until a crate is known, it counts as empty.
    const auto [known, isNew] = lookup.known.try_emplace (id);
    if (! isNew) return known->second;

    const auto& crate = found->second.crate;
    Places places;

    if (crate.kind == Crate::Kind::smart)
    {
        places.resize (catalog.entries().size());
        std::iota (places.begin(), places.end(), 0u);
        places = filtered (std::move (places), parseFilter (crate.rule), lookup);
    }
    else if (crate.kind == Crate::Kind::crate)
    {
        places.reserve (found->second.tracks.size());
        for (const auto track : found->second.tracks) if (const auto place = catalog.indexOf (track)) places.push_back (*place);
    }
    else
    {
        // A folder has what is in it, each track once.
        std::vector<const Crate*> inside;
        for (auto& [other, entry] : catalog.crates) if (entry.crate.parent == id) inside.push_back (&entry.crate);
        std::stable_sort (inside.begin(), inside.end(), [] (auto* a, auto* b) { return a->position < b->position; });

        std::unordered_set<std::uint32_t> seen;
        for (const auto* child : inside)
            for (const auto place : placesIn (child->id, lookup)) if (seen.insert (place).second) places.push_back (place);
    }

    return lookup.known[id] = std::move (places);
}

Library::Impl::Places Library::Impl::filtered (Places places, const Filter& filter, Lookup& lookup) const
{
    const auto& entries = catalog.entries();

    for (auto& condition : filter.conditions)
    {
        if (condition.kind != Condition::Kind::crate)
        {
            std::erase_if (places, [&] (auto place) { return ! meets (entries[place], condition, lookup.now); });
            continue;
        }

        std::vector<bool> isIn (entries.size());
        for (const auto id : cratesNamed (condition.texts[0].text)) for (const auto place : placesIn (id, lookup)) isIn[place] = true;
        std::erase_if (places, [&] (auto place) { return isIn[place] == condition.isExcluded; });
    }

    return places;
}

Matches Library::search (const Query& query) const
{
    const auto now = secondsNow();
    auto filter = parseFilter (query.text);
    Matches result;
    result.notices = std::move (filter.notices);

    const std::shared_lock lock (impl->reading);
    const auto& entries = impl->catalog.entries();

    for (auto& c : filter.conditions)
        if (c.kind == Condition::Kind::crate && impl->cratesNamed (c.texts[0].text).empty())
            result.notices.push_back ("There is no crate named " + quoteText (c.texts[0].text));

    Impl::Lookup lookup { now, {} };
    Impl::Places places;
    if (query.crate) places = impl->placesIn (*query.crate, lookup);
    else
    {
        places.resize (entries.size());
        std::iota (places.begin(), places.end(), 0u);
    }
    places = impl->filtered (std::move (places), filter, lookup);
    result.total = (int) places.size();

    const auto* after = query.after ? impl->catalog.find (*query.after) : nullptr;
    const auto sort = query.sort == SortBy::fit && after == nullptr ? SortBy::title : query.sort;

    std::vector<Row> rows (places.size());
    for (std::size_t i = 0; i < places.size(); ++i) rows[i] = { 0, places[i], (std::uint32_t) i, 0 };

    std::vector<std::string_view> justPlayed;
    if (after != nullptr)
    {
        // Artists that were heard in the last twenty minutes, besides the current one, who counts already.
        for (auto& e : entries)
            if (now - e.track->lastPlayedAt < 1200 && ! e.field (Field::artist).empty()) justPlayed.push_back (e.field (Field::artist));
    }
    const auto isTonight = [&] (const Track& t) { return t.lastPlayedAt > 0 && now - t.lastPlayedAt < 6 * 3600; };
    const auto artistWasHeard = [&] (const Entry& e) { return std::find (justPlayed.begin(), justPlayed.end(), e.field (Field::artist)) != justPlayed.end(); };

    if (after != nullptr)
    {
        const auto current = sideOf (*after);
        for (auto& row : rows)
        {
            const auto& e = entries[row.place];
            row.fit = weigh (current, sideOf (e)).score();
            if (e.track->isMissing)         row.fit = 0;
            else if (isTonight (*e.track))  row.fit *= 0.05f;
            else if (artistWasHeard (e))    row.fit *= 0.85f;
        }
    }

    if (sort == SortBy::title || sort == SortBy::artist)
    {
        const auto ranks = impl->catalog.alphabet (sort == SortBy::title ? Field::title : Field::artist);
        for (auto& row : rows) row.key = query.descending ? -(double) (*ranks)[row.place] : (*ranks)[row.place];
    }
    else if (sort == SortBy::fit)           for (auto& row : rows) row.key = -row.fit;
    else if (sort == SortBy::position)      for (auto& row : rows) row.key = query.descending ? -(double) row.order : row.order;
    else                                    for (auto& row : rows) row.key = sortKey (entries[row.place], sort, query.descending);

    const auto first = std::min ((std::size_t) std::max (0, query.offset), rows.size());
    const auto last = query.limit > 0 ? std::min (first + (std::size_t) query.limit, rows.size()) : rows.size();
    const auto isBefore = [] (const Row& a, const Row& b) { return a.key != b.key ? a.key < b.key : a.order < b.order; };
    if (last < rows.size() / 4) std::partial_sort (rows.begin(), rows.begin() + (std::ptrdiff_t) last, rows.end(), isBefore);
    else                        std::sort (rows.begin(), rows.end(), isBefore);

    result.items.reserve (last - first);
    for (auto i = first; i < last; ++i)
    {
        const auto& e = entries[rows[i].place];
        Match match { e.track, rows[i].fit, {} };
        if (after != nullptr)
        {
            match.reason = weigh (sideOf (*after), sideOf (e)).reason();
            if (e.track == after->track)            {}
            else if (e.track->isMissing)            match.reason = "the file is missing";
            else if (isTonight (*e.track))          match.reason = "played " + agoText (now - e.track->lastPlayedAt) + ", " + match.reason;
            else if (artistWasHeard (e))            match.reason = "artist was heard just now, " + match.reason;
        }
        result.items.push_back (std::move (match));
    }
    return result;
}
}
