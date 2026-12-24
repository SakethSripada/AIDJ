#pragma once

#include "library/Backups.h"
#include "library/Filter.h"
#include "library/Store.h"
#include <deque>
#include <mutex>
#include <shared_mutex>

namespace aidj::library
{
std::int64_t secondsNow();                      // Unix time

/** Whether two states of a track are the same in all that can change. */
bool isSame (const Track&, const Track&);

/** Enough to take a change back: how everything that it touched was before, and how it left it. */
struct Change
{
    template <class T> struct Step { T before, after; };        // null or nothing: it didn't exist

    std::string what;                           // "edited \"Rooms\"", as undo() returns it
    std::map<TrackId, Step<TrackRef>> tracks;
    std::map<CrateId, Step<std::optional<CrateEntry>>> crates;
};

struct Library::Impl
{
    explicit Impl (const std::string& file) : store (file), backups (file) { store.loadInto (catalog); }

    // Changes take `writing` for as long as they need. They work on the catalog without `reading`, because
    // nobody else changes it, and take that only for the moment in which the new state is put in place.
    std::mutex writing;
    mutable std::shared_mutex reading;

    Store store;
    Catalog catalog;
    std::deque<Change> undoable;
    TagReader readTags;
    Backups backups;

    std::mutex listenerLock;
    std::map<int, Listener> listeners;
    int nextListener = 1;

    /** Saves, shows and, if `undo` is given, notes a change. Call with `writing` held. */
    Status commit (Batch, Change* undo);
    void remember (Change);
    void notify (const std::vector<TrackId>&);

    /** The crates of a collection, whose tracks have these ids by now. Returns how many there are. */
    int mergeLists (const Collection&, const std::vector<TrackId>& ids, Change&, ImportReport&);

    /** A change to one track, from start to end. `edit` returns false if there is nothing to do.
        `what` is empty for changes that no person made. */
    Status editTrack (TrackId, const std::string& what, const std::function<Result<bool> (Track&, Entry&)>& edit);
    Status editCrate (CrateId, const std::string& what, const std::function<Status (CrateEntry&)>& edit);

    // Search. Call with `reading` held. ----------------------------------------------------------------
    /** Places in the catalog, in the order of the crate; duplicates in it stay. */
    std::vector<std::uint32_t> placesIn (CrateId, std::int64_t now, int depth = 0) const;
    std::vector<std::uint32_t> filtered (std::vector<std::uint32_t>, const Filter&, std::int64_t now, int depth) const;
    /** By name, by the path "Folder/Name", or by id. */
    std::vector<CrateId> cratesNamed (const std::string& foldedName) const;
};
}
