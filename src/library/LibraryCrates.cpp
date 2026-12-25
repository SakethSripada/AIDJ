#include "LibraryImpl.h"
#include "base/Text.h"
#include <algorithm>

namespace spritz::library
{
namespace
{
Error noSuchCrate (CrateId id)                  { return { "There is no crate c" + std::to_string (id) + "." }; }

/** Sorted, each only once, and only those that exist. */
std::vector<int> cleaned (std::vector<int> positions, std::size_t size)
{
    std::sort (positions.begin(), positions.end());
    positions.erase (std::unique (positions.begin(), positions.end()), positions.end());
    std::erase_if (positions, [&] (int p) { return p < 0 || p >= (int) size; });
    return positions;
}

std::vector<TrackId> takeOut (std::vector<TrackId>& from, const std::vector<int>& positions)
{
    std::vector<TrackId> taken, left;
    auto next = positions.begin();
    for (int i = 0; i < (int) from.size(); ++i)
    {
        const auto isTaken = next != positions.end() && *next == i;
        (isTaken ? taken : left).push_back (from[(std::size_t) i]);
        if (isTaken) ++next;
    }
    from = std::move (left);
    return taken;
}

/** Why a crate can't be saved like this, or nothing. */
std::optional<Error> problemWith (const Crate& crate, const std::map<CrateId, CrateEntry>& all)
{
    if (crate.name.find_first_not_of (" \t\n") == std::string::npos) return Error { "A crate needs a name." };

    // The way up must end at the top, and lead only through folders. It passes each folder once at most.
    auto parent = crate.parent;
    for (std::size_t steps = 0; parent != 0; ++steps)
    {
        const auto found = all.find (parent);
        if (found == all.end())                         return Error { "The folder c" + std::to_string (parent) + " doesn't exist." };
        if (found->second.crate.kind != Crate::Kind::folder) return Error { quoteText (found->second.crate.name) + " is a crate. Only folders can hold crates." };
        if (parent == crate.id || steps > all.size())   return Error { "A folder can't be inside itself." };
        parent = found->second.crate.parent;
    }
    return {};
}
}

Status Library::Impl::editCrate (CrateId id, const std::string& what, const std::function<Status (CrateEntry&)>& edit)
{
    {
        const std::scoped_lock lock (writing);
        const auto found = catalog.crates.find (id);
        if (found == catalog.crates.end()) return noSuchCrate (id);

        auto entry = found->second;
        if (auto done = edit (entry); ! done) return done;

        Change change { what + " " + quoteText (entry.crate.name), {}, {} };
        Batch batch;
        batch.crates.push_back (std::move (entry));
        if (auto done = commit (std::move (batch), &change); ! done) return done;
        remember (std::move (change));
    }

    notify ({});
    return Ok();
}

std::vector<Crate> Library::crates() const
{
    const std::shared_lock lock (impl->reading);
    // Each with a lookup of its own, so that rules in a circle count the same as when the crate is opened.
    const auto placesOf = [&, now = secondsNow()] (CrateId id) { Impl::Lookup lookup { now, {} }; return impl->placesIn (id, lookup); };
    std::vector<Crate> result;

    for (auto& [id, entry] : impl->catalog.crates)
    {
        result.push_back (entry.crate);
        result.back().trackCount = entry.crate.kind == Crate::Kind::crate ? (int) entry.tracks.size() : (int) placesOf (id).size();
    }

    std::stable_sort (result.begin(), result.end(), [] (auto& a, auto& b)
                      { return a.parent != b.parent ? a.parent < b.parent : a.position < b.position; });
    return result;
}

std::vector<TrackRef> Library::tracksIn (CrateId id) const
{
    const std::shared_lock lock (impl->reading);
    std::vector<TrackRef> result;
    Impl::Lookup lookup { secondsNow(), {} };
    for (const auto place : impl->placesIn (id, lookup)) result.push_back (impl->catalog.entries()[place].track);
    return result;
}

Result<CrateId> Library::createCrate (Crate crate)
{
    CrateId id = 0;
    {
        const std::scoped_lock lock (impl->writing);
        auto& all = impl->catalog.crates;
        crate.id = 0;
        crate.trackCount = 0;
        if (auto problem = problemWith (crate, all)) return *problem;

        // At the end of its folder.
        crate.position = 0;
        for (auto& [other, entry] : all) if (entry.crate.parent == crate.parent) crate.position = std::max (crate.position, entry.crate.position + 1);

        Change change { std::string ("made the ") + (crate.kind == Crate::Kind::folder ? "folder " : "crate ") + quoteText (crate.name), {}, {} };
        Batch batch;
        batch.crates.push_back ({ crate, {} });
        if (auto done = impl->commit (std::move (batch), &change); ! done) return done.error();
        id = change.crates.begin()->first;
        impl->remember (std::move (change));
    }

    impl->notify ({});
    return id;
}

Status Library::updateCrate (const Crate& crate)
{
    return impl->editCrate (crate.id, "changed the crate", [&] (CrateEntry& entry) -> Status
    {
        if (auto problem = problemWith (crate, impl->catalog.crates)) return *problem;
        if (crate.kind != entry.crate.kind) return Error { "The kind of a crate can't be changed. Make a new one." };
        entry.crate = crate;
        entry.crate.trackCount = 0;
        return Ok();
    });
}

Status Library::removeCrate (CrateId id)
{
    {
        const std::scoped_lock lock (impl->writing);
        const auto& all = impl->catalog.crates;
        const auto found = all.find (id);
        if (found == all.end()) return noSuchCrate (id);

        // With everything inside it.
        Batch batch;
        batch.removedCrates.push_back (id);
        for (std::size_t i = 0; i < batch.removedCrates.size(); ++i)
            for (auto& [other, entry] : all) if (entry.crate.parent == batch.removedCrates[i]) batch.removedCrates.push_back (other);

        Change change { "removed the crate " + quoteText (found->second.crate.name), {}, {} };
        if (auto done = impl->commit (std::move (batch), &change); ! done) return done;
        impl->remember (std::move (change));
    }

    impl->notify ({});
    return Ok();
}

Status Library::addToCrate (CrateId id, const std::vector<TrackId>& tracks, int position)
{
    return impl->editCrate (id, "added tracks to", [&] (CrateEntry& entry) -> Status
    {
        if (entry.crate.kind != Crate::Kind::crate) return Error { quoteText (entry.crate.name) + " is a folder or a smart crate, which tracks can't be put into." };
        for (const auto track : tracks)
            if (impl->catalog.find (track) == nullptr) return Error { "There is no track t" + std::to_string (track) + " in the library." };

        const auto at = position < 0 ? entry.tracks.size() : std::min ((std::size_t) position, entry.tracks.size());
        entry.tracks.insert (entry.tracks.begin() + (std::ptrdiff_t) at, tracks.begin(), tracks.end());
        return Ok();
    });
}

Status Library::removeFromCrate (CrateId id, const std::vector<int>& positions)
{
    return impl->editCrate (id, "took tracks out of", [&] (CrateEntry& entry) -> Status
    {
        takeOut (entry.tracks, cleaned (positions, entry.tracks.size()));
        return Ok();
    });
}

Status Library::moveInCrate (CrateId id, const std::vector<int>& positions, int to)
{
    return impl->editCrate (id, "moved tracks in", [&] (CrateEntry& entry) -> Status
    {
        // `to` is a gap between tracks as they are now, before those that move are taken out.
        const auto moving = cleaned (positions, entry.tracks.size());
        const auto gap = std::clamp (to, 0, (int) entry.tracks.size());
        const auto before = std::lower_bound (moving.begin(), moving.end(), gap) - moving.begin();
        const auto taken = takeOut (entry.tracks, moving);
        entry.tracks.insert (entry.tracks.begin() + (gap - before), taken.begin(), taken.end());
        return Ok();
    });
}
}
