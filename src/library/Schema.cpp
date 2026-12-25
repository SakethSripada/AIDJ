#include "Schema.h"
#include <SQLiteCpp/Transaction.h>
#include <array>

namespace spritz::library
{
namespace
{
/** Entry n brings version n to n + 1. Entries that have been in a release never change. */
constexpr std::array migrations
{
    R"sql(
    CREATE TABLE tracks (
        id INTEGER PRIMARY KEY AUTOINCREMENT,       -- never used again after a track is removed
        path TEXT NOT NULL UNIQUE,
        title TEXT NOT NULL, artist TEXT NOT NULL, album TEXT NOT NULL, genre TEXT NOT NULL, comment TEXT NOT NULL, label TEXT NOT NULL,
        year INTEGER NOT NULL, rating INTEGER NOT NULL, color INTEGER NOT NULL,
        tags TEXT NOT NULL,                         -- one on each line
        seconds REAL NOT NULL, file_bpm REAL NOT NULL, file_key TEXT NOT NULL, file_grid BLOB,
        cues BLOB, cues_are_aligned INTEGER NOT NULL,
        has_stems INTEGER NOT NULL, is_missing INTEGER NOT NULL, grid_is_locked INTEGER NOT NULL,
        added_at INTEGER NOT NULL, last_played_at INTEGER NOT NULL, play_count INTEGER NOT NULL
    );
    CREATE TABLE analyses (track INTEGER PRIMARY KEY REFERENCES tracks (id) ON DELETE CASCADE, data BLOB NOT NULL);
    CREATE TABLE crates (
        id INTEGER PRIMARY KEY AUTOINCREMENT,
        parent INTEGER NOT NULL,                    -- 0 at the top
        kind INTEGER NOT NULL, name TEXT NOT NULL, rule TEXT NOT NULL, position INTEGER NOT NULL
    );
    CREATE TABLE crate_tracks (
        crate INTEGER NOT NULL REFERENCES crates (id) ON DELETE CASCADE,
        position INTEGER NOT NULL, track INTEGER NOT NULL,
        PRIMARY KEY (crate, position)
    ) WITHOUT ROWID;
    CREATE TABLE plays (                            -- stays when a track is removed
        id INTEGER PRIMARY KEY, track INTEGER NOT NULL, at INTEGER NOT NULL, seconds_heard REAL NOT NULL, set_name TEXT NOT NULL
    );
    CREATE INDEX plays_by_time ON plays (at);
    )sql",

    // So that the history can still be read when a track has been removed.
    R"sql(
    ALTER TABLE plays ADD COLUMN artist TEXT NOT NULL DEFAULT '';
    ALTER TABLE plays ADD COLUMN title TEXT NOT NULL DEFAULT '';
    UPDATE plays SET artist = tracks.artist, title = tracks.title FROM tracks WHERE tracks.id = plays.track;
    )sql"
};
}

SQLite::Database connect (const std::string& file, bool readOnly)
{
    SQLite::Database database (file, readOnly ? SQLite::OPEN_READONLY : SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE, 5000);
    database.exec ("PRAGMA foreign_keys = ON; PRAGMA cache_size = -16000; PRAGMA mmap_size = 268435456");
    // With a write-ahead log, a crash of the machine can cost the last changes but never the file.
    if (! readOnly) database.exec ("PRAGMA journal_mode = WAL; PRAGMA synchronous = NORMAL");
    return database;
}

int schemaVersion (SQLite::Database& database)  { return database.execAndGet ("PRAGMA user_version").getInt(); }
int newestSchemaVersion()                       { return (int) migrations.size(); }

void migrate (SQLite::Database& database, int target)
{
    if (target <= 0) target = newestSchemaVersion();
    const auto version = schemaVersion (database);
    if (version >= target) return;

    SQLite::Transaction transaction (database);
    for (auto i = (std::size_t) version; i < (std::size_t) target; ++i) database.exec (migrations[i]);
    database.exec ("PRAGMA user_version = " + std::to_string (target));
    transaction.commit();
}
}
