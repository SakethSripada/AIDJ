#include "LiveSource.h"

// The library as the window sees it. Its changes go to the disk, so none is made on the message thread.
namespace spritz::ui
{
/** On whichever thread made the change. */
void LiveSource::libraryChanged (const std::vector<TrackId>& ids)
{
    reads.later ([this, ids]
    {
        if (ids.empty()) pictures.renewAll();
        for (const auto id : ids) pictures.renew (id);
    });
    renewCrates();
}

/** The number of the version goes up once the crates have been read too, and an import that adds a hundred tracks
    a second doesn't read them a hundred times. */
void LiveSource::renewCrates()
{
    if (isRenewing.exchange (true)) return;
    reads.run ([this] { isRenewing = false; return library.crates(); },
               [this] (std::vector<library::Crate> crates) { shelves = std::move (crates); ++version; });
}

void LiveSource::search (const library::Query& q, std::function<void (library::Matches)> done)
{
    reads.run ([this, q] { return library.search (q); }, std::move (done));
}

void LiveSource::createCrate (const library::Crate& c, std::function<void (library::CrateId)> done)
{
    acts.run ([this, c] { return library.createCrate (c); }, [this, done = std::move (done)] (const Result<library::CrateId>& made)
    {
        if (made) { if (done) done (*made); }
        else if (onProblem) onProblem (made.error().message);
    });
}

void LiveSource::updateCrate (const library::Crate& c)          { act ([this, c] { return library.updateCrate (c); }); }
void LiveSource::removeCrate (library::CrateId id)              { act ([this, id] { return library.removeCrate (id); }); }

void LiveSource::addToCrate (library::CrateId id, const std::vector<TrackId>& tracks, int position)
{
    act ([=, this] { return library.addToCrate (id, tracks, position); });
}

void LiveSource::removeFromCrate (library::CrateId id, const std::vector<int>& positions)
{
    act ([=, this] { return library.removeFromCrate (id, positions); });
}

void LiveSource::moveInCrate (library::CrateId id, const std::vector<int>& positions, int to)
{
    act ([=, this] { return library.moveInCrate (id, positions, to); });
}

void LiveSource::updateTrack (const Track& t)                   { act ([this, t] { return library.update (t); }); }

void LiveSource::setGrid (TrackId id, const BeatGrid& grid)
{
    act ([this, id, grid]
    {
        const auto status = library.setGrid (id, grid);
        if (const auto changed = library.find (id); status && changed != nullptr) booth.updateTrack (changed);
        return status;
    });
}

void LiveSource::undoInLibrary (std::function<void (std::string)> done)
{
    acts.run ([this] { return library.undo().value_or (std::string()); }, [done = std::move (done)] (std::string what) { if (done) done (std::move (what)); });
}

void LiveSource::removeTracks (const std::vector<TrackId>& ids)
{
    act ([this, ids]
    {
        for (const auto id : ids) if (const auto status = library.remove (id); ! status) return status;
        return Status (Ok {});
    });
}

void LiveSource::analyze (const std::vector<TrackId>& ids)      { acts.run ([this, ids] { session->analyze (ids, person); }); }
void LiveSource::separate (const std::vector<TrackId>& ids)     { acts.run ([this, ids] { session->separate (ids, person); }); }
void LiveSource::import (const std::vector<std::string>& paths) { acts.run ([this, paths] { session->import (paths, person); }); }
}
