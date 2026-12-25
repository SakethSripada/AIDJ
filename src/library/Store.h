#pragma once

#include "library/Catalog.h"
#include <SQLiteCpp/SQLiteCpp.h>
#include <memory>

/** The library's file. Every statement of SQL is here and in Schema.cpp. Throws SQLite::Exception. */
namespace spritz::library
{
/** Changes that are saved together or not at all. */
struct Batch
{
    std::vector<Entry> tracks;                  // new ones have the id 0 until they are saved
    std::vector<TrackId> removedTracks;
    std::vector<CrateEntry> crates;             // new ones too
    std::vector<CrateId> removedCrates;

    bool isEmpty() const                        { return tracks.empty() && removedTracks.empty() && crates.empty() && removedCrates.empty(); }
};

class Store
{
public:
    explicit Store (const std::string& file);

    void loadInto (Catalog&);
    /** Gives new tracks and crates their ids. `before` is what the catalog holds now, to write only what differs. */
    void save (Batch&, const Catalog& before);
    void addPlay (const Played&, const Track& after);
    std::vector<Played> history (int limit);

private:
    void saveTrack (Entry&, const Catalog& before);
    void saveCrate (CrateEntry&, const Catalog& before);
    SQLite::Statement& prepared (const char* sql);

    SQLite::Database database;
    std::map<const char*, std::unique_ptr<SQLite::Statement>> statements;
};
}
