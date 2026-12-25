#pragma once

#include "library/Backups.h"
#include "library/Filter.h"
#include "library/Store.h"
#include <condition_variable>
#include <deque>
#include <mutex>
#include <shared_mutex>
#include <thread>
#include <unordered_map>

namespace spritz::library
{
std::int64_t secondsNow();                      // Unix time

/** Whether two states of a track are the same in all that can change. */
bool isSame (const Track&, const Track&);

/** Enough to take a change back: how everything that it touched was before, and how it left it. */
struct Change
{
    struct TrackStep { TrackRef before, after; bool cuesWereAligned = false; };             // null: it didn't exist
    struct CrateStep { std::optional<CrateEntry> before, after; };

    std::string what;                           // "edited \"Rooms\"", as undo() returns it
    std::map<TrackId, TrackStep> tracks;
    std::map<CrateId, CrateStep> crates;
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

    struct Listening { Listener call; std::vector<std::thread::id> callers; bool isRemoved = false; };
    std::mutex listenerLock;
    std::condition_variable callEnded;
    std::map<int, std::shared_ptr<Listening>> listeners;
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
    Status markMissing (const std::vector<std::pair<TrackId, bool>>&);
    Status editCrate (CrateId, const std::string& what, const std::function<Status (CrateEntry&)>& edit);

    // Search. Call with `reading` held. ----------------------------------------------------------------
    using Places = std::vector<std::uint32_t>;  // in the catalog
    /** One question about crates. Each crate is looked through once, however many rules refer to it. */
    struct Lookup { std::int64_t now = 0; std::unordered_map<CrateId, Places> known; };
    /** In the order of the crate; duplicates in it stay. */
    Places placesIn (CrateId, Lookup&) const;
    Places filtered (Places, const Filter&, Lookup&) const;
    /** By name, by the path "Folder/Name", or by id. */
    std::vector<CrateId> cratesNamed (const std::string& foldedName) const;
};
}
