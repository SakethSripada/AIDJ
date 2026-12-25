#include "Catalog.h"
#include "Files.h"
#include "Folding.h"
#include <algorithm>
#include <numeric>

namespace spritz::library
{
Entry::Entry (TrackRef t, bool aligned) : track (std::move (t)), cuesAreAligned (aligned)
{
    std::string tags;
    for (auto& tag : track->tags) tags += (tags.empty() ? "" : ", ") + tag;

    const std::array<std::string, numFields> fields { track->title, track->artist, track->album, track->genre, track->label,
                                                      track->comment, tags, fileName (track->path) };
    for (std::size_t i = 0; i < numFields; ++i)
    {
        auto words = folded (fields[i]);
        std::replace (words.begin(), words.end(), '\n', ' ');
        text += words;
        ends[i] = (std::uint32_t) text.size();
        text += '\n';
    }

    if (const auto* a = track->analysis.get())
    {
        if (a->grid.isValid()) bpm = (float) a->grid.bpm();
        key = a->key;
        energy = a->energy;

        double beats = 0;
        for (auto& span : a->vocals) beats += span.end - span.start;
        const auto length = (double) a->bars * a->grid.beatsPerBar;
        vocals = length > 0 ? (float) std::clamp (beats / length, 0.0, 1.0) : 0.0f;
    }

    if (bpm <= 0) bpm = (float) track->fileBpm;
    if (! key) key = Key::parse (track->fileKey);
}

std::string_view Entry::field (Field f) const
{
    const auto i = (std::size_t) f;
    const auto start = i == 0 ? 0 : ends[i - 1] + 1;
    return std::string_view (text).substr (start, ends[i] - start);
}

void Catalog::reserve (std::size_t size)
{
    all.reserve (size);
    places.reserve (size);
    paths.reserve (size);
}

/** Unless another track has taken the path over already, when several move at once. */
void Catalog::forgetPath (const Track& track)
{
    if (const auto found = paths.find (pathKey (track.path)); found != paths.end() && found->second == track.id) paths.erase (found);
}

void Catalog::put (Entry entry)
{
    const auto id = entry.track->id;

    if (const auto found = places.find (id); found != places.end())
    {
        auto& old = all[found->second];
        if (old.track->path != entry.track->path)
        {
            forgetPath (*old.track);
            paths[pathKey (entry.track->path)] = id;
        }
        if (old.text != entry.text) alphabets.fill (nullptr);
        old = std::move (entry);
        return;
    }

    paths[pathKey (entry.track->path)] = id;
    places[id] = (std::uint32_t) all.size();
    all.push_back (std::move (entry));
    alphabets.fill (nullptr);
}

void Catalog::remove (TrackId id)
{
    const auto found = places.find (id);
    if (found == places.end()) return;

    const auto place = found->second;
    forgetPath (*all[place].track);
    places.erase (found);

    if (place + 1 != all.size())
    {
        all[place] = std::move (all.back());
        places[all[place].track->id] = place;
    }
    all.pop_back();
    alphabets.fill (nullptr);
}

std::optional<std::uint32_t> Catalog::indexOf (TrackId id) const
{
    const auto found = places.find (id);
    return found != places.end() ? std::optional (found->second) : std::nullopt;
}

const Entry* Catalog::find (TrackId id) const
{
    const auto place = indexOf (id);
    return place ? &all[*place] : nullptr;
}

const Entry* Catalog::findPath (const std::string& path) const
{
    const auto found = paths.find (pathKey (path));
    return found != paths.end() ? find (found->second) : nullptr;
}

std::shared_ptr<const std::vector<std::uint32_t>> Catalog::alphabet (Field field) const
{
    const std::scoped_lock lock (alphabetLock);
    auto& known = alphabets[(std::size_t) field];
    if (known != nullptr) return known;

    std::vector<std::uint32_t> order (all.size());
    std::iota (order.begin(), order.end(), 0u);
    std::sort (order.begin(), order.end(), [&] (auto a, auto b)
    {
        const auto left = all[a].field (field), right = all[b].field (field);
        return left != right ? left < right : all[a].track->id < all[b].track->id;
    });

    std::vector<std::uint32_t> ranks (all.size());
    for (std::uint32_t i = 0; i < order.size(); ++i) ranks[order[i]] = i;
    return known = std::make_shared<const std::vector<std::uint32_t>> (std::move (ranks));
}
}
