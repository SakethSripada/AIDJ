#include "Store.h"
#include "Codec.h"
#include "Schema.h"
#include <algorithm>
#include <thread>

namespace spritz::library
{
namespace
{
std::span<const unsigned char> bytesOf (const SQLite::Column& column)
{
    const auto* data = (const unsigned char*) column.getBlob();
    return { data, data != nullptr ? (std::size_t) column.getBytes() : 0 };
}

void bindBytes (SQLite::Statement& statement, int index, const Bytes& bytes)
{
    if (bytes.empty())  statement.bind (index);
    else                statement.bind (index, bytes.data(), (int) bytes.size());
}

std::string joined (const std::vector<std::string>& tags)
{
    std::string text;
    for (auto tag : tags)
    {
        std::replace (tag.begin(), tag.end(), '\n', ' ');
        if (! tag.empty()) text += (text.empty() ? "" : "\n") + tag;
    }
    return text;
}

std::vector<std::string> lines (std::string_view text)
{
    std::vector<std::string> result;
    while (! text.empty())
    {
        const auto end = std::min (text.find ('\n'), text.size());
        if (end > 0) result.emplace_back (text.substr (0, end));
        text.remove_prefix (std::min (end + 1, text.size()));
    }
    return result;
}

struct LoadedRow { std::shared_ptr<Track> track; bool cuesAreAligned = false; Bytes analysis; };

/** Columns in the order of `trackColumns`. */
constexpr auto trackColumns = "id, path, title, artist, album, genre, comment, label, year, rating, color, tags, seconds, file_bpm, file_key, "
                              "file_grid, cues, cues_are_aligned, has_stems, is_missing, grid_is_locked, added_at, last_played_at, play_count";

LoadedRow readRow (SQLite::Statement& row)
{
    LoadedRow result { std::make_shared<Track>(), false, {} };
    auto& t = *result.track;
    int column = 0;
    const auto next = [&] { return row.getColumn (column++); };

    t.id = next().getInt64();
    for (auto* text : { &t.path, &t.title, &t.artist, &t.album, &t.genre, &t.comment, &t.label }) *text = next().getString();
    t.year = next().getInt();
    t.rating = next().getInt();
    t.color = next().getUInt();
    t.tags = lines (next().getString());
    t.seconds = next().getDouble();
    t.fileBpm = next().getDouble();
    t.fileKey = next().getString();
    t.fileGrid = unpackGrid (bytesOf (next()));
    t.cues = unpackCues (bytesOf (next()));
    result.cuesAreAligned = next().getInt() != 0;
    for (auto* flag : { &t.hasStems, &t.isMissing, &t.gridIsLocked }) *flag = next().getInt() != 0;
    t.addedAt = next().getInt64();
    t.lastPlayedAt = next().getInt64();
    t.playCount = next().getInt();
    return result;
}
}

Store::Store (const std::string& file) : database (connect (file))
{
    migrate (database);
}

SQLite::Statement& Store::prepared (const char* sql)
{
    auto& statement = statements[sql];
    if (statement == nullptr) statement = std::make_unique<SQLite::Statement> (database, sql);
    statement->reset();
    statement->clearBindings();
    return *statement;
}

void Store::loadInto (Catalog& catalog)
{
    std::vector<LoadedRow> rows;
    rows.reserve ((std::size_t) database.execAndGet ("SELECT count(*) FROM tracks").getInt());

    SQLite::Statement tracks (database, std::string ("SELECT ") + trackColumns + ", data FROM tracks LEFT JOIN analyses ON track = id ORDER BY id");
    const auto dataColumn = tracks.getColumnCount() - 1;
    while (tracks.executeStep())
    {
        rows.push_back (readRow (tracks));
        const auto data = bytesOf (tracks.getColumn (dataColumn));
        rows.back().analysis.assign (data.begin(), data.end());
    }

    // Unpacking takes longer than reading, and every track can be done by itself.
    std::vector<Entry> entries (rows.size());
    const auto numWorkers = std::clamp<std::size_t> (std::thread::hardware_concurrency(), 1, rows.size() / 1000 + 1);
    const auto unpackPart = [&] (std::size_t part)
    {
        for (auto i = rows.size() * part / numWorkers; i < rows.size() * (part + 1) / numWorkers; ++i)
        {
            auto row = std::move (rows[i]);
            if (! row.analysis.empty()) row.track->analysis = unpackAnalysis (row.analysis);
            entries[i] = Entry (std::move (row.track), row.cuesAreAligned);
        }
    };

    std::vector<std::thread> workers;
    for (std::size_t part = 1; part < numWorkers; ++part) workers.emplace_back (unpackPart, part);
    unpackPart (0);
    for (auto& worker : workers) worker.join();

    catalog.reserve (entries.size());
    for (auto& entry : entries) catalog.put (std::move (entry));

    SQLite::Statement crates (database, "SELECT id, parent, kind, name, rule, position FROM crates");
    while (crates.executeStep())
    {
        CrateEntry entry;
        auto& c = entry.crate;
        c.id = crates.getColumn (0).getInt64();
        c.parent = crates.getColumn (1).getInt64();
        c.kind = (Crate::Kind) std::clamp (crates.getColumn (2).getInt(), 0, (int) Crate::Kind::smart);
        c.name = crates.getColumn (3).getString();
        c.rule = crates.getColumn (4).getString();
        c.position = crates.getColumn (5).getInt();
        catalog.crates[c.id] = std::move (entry);
    }

    SQLite::Statement content (database, "SELECT crate, track FROM crate_tracks ORDER BY crate, position");
    while (content.executeStep())
        if (const auto crate = catalog.crates.find (content.getColumn (0).getInt64()); crate != catalog.crates.end())
            if (const auto id = content.getColumn (1).getInt64(); catalog.find (id) != nullptr) crate->second.tracks.push_back (id);
}

void Store::save (Batch& batch, const Catalog& before)
{
    SQLite::Transaction transaction (database);

    for (const auto id : batch.removedTracks)
    {
        auto& remove = prepared ("DELETE FROM tracks WHERE id = ?");
        remove.bind (1, id);
        remove.exec();
    }

    // Two tracks can swap their paths in one batch, for example when a folder is moved.
    for (auto& entry : batch.tracks)
        if (const auto* old = before.find (entry.track->id); old != nullptr && old->track->path != entry.track->path)
        {
            auto& free = prepared ("UPDATE tracks SET path = '?' || id WHERE id = ?");
            free.bind (1, entry.track->id);
            free.exec();
        }

    for (auto& entry : batch.tracks) saveTrack (entry, before);

    for (const auto id : batch.removedCrates)
    {
        auto& remove = prepared ("DELETE FROM crates WHERE id = ?");
        remove.bind (1, id);
        remove.exec();
    }
    for (auto& entry : batch.crates) saveCrate (entry, before);

    transaction.commit();
}

void Store::saveTrack (Entry& entry, const Catalog& before)
{
    const auto& t = *entry.track;
    const auto* old = before.find (t.id);

    auto& save = prepared ("INSERT INTO tracks (id, path, title, artist, album, genre, comment, label, year, rating, color, tags, seconds, file_bpm, "
                           "file_key, file_grid, cues, cues_are_aligned, has_stems, is_missing, grid_is_locked, added_at, last_played_at, play_count) "
                           "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
                           "ON CONFLICT (id) DO UPDATE SET path = excluded.path, title = excluded.title, artist = excluded.artist, album = excluded.album, "
                           "genre = excluded.genre, comment = excluded.comment, label = excluded.label, year = excluded.year, rating = excluded.rating, "
                           "color = excluded.color, tags = excluded.tags, seconds = excluded.seconds, file_bpm = excluded.file_bpm, "
                           "file_key = excluded.file_key, file_grid = excluded.file_grid, cues = excluded.cues, "
                           "cues_are_aligned = excluded.cues_are_aligned, has_stems = excluded.has_stems, is_missing = excluded.is_missing, "
                           "grid_is_locked = excluded.grid_is_locked, added_at = excluded.added_at, last_played_at = excluded.last_played_at, "
                           "play_count = excluded.play_count");
    int index = 1;
    if (t.id != 0)  save.bind (index++, t.id);
    else            save.bind (index++);
    for (auto* text : { &t.path, &t.title, &t.artist, &t.album, &t.genre, &t.comment, &t.label }) save.bind (index++, *text);
    save.bind (index++, t.year);
    save.bind (index++, t.rating);
    save.bind (index++, t.color);
    save.bind (index++, joined (t.tags));
    save.bind (index++, t.seconds);
    save.bind (index++, t.fileBpm);
    save.bind (index++, t.fileKey);
    bindBytes (save, index++, pack (t.fileGrid));
    bindBytes (save, index++, pack (t.cues));
    for (const auto flag : { entry.cuesAreAligned, t.hasStems, t.isMissing, t.gridIsLocked }) save.bind (index++, flag ? 1 : 0);
    save.bind (index++, t.addedAt);
    save.bind (index++, t.lastPlayedAt);
    save.bind (index++, t.playCount);
    save.exec();

    if (t.id == 0)
    {
        auto numbered = std::make_shared<Track> (t);
        numbered->id = database.getLastInsertRowid();
        entry.track = std::move (numbered);
    }

    const auto& saved = *entry.track;
    if (saved.analysis == (old != nullptr ? old->track->analysis : nullptr)) return;

    if (saved.analysis == nullptr)
    {
        auto& remove = prepared ("DELETE FROM analyses WHERE track = ?");
        remove.bind (1, saved.id);
        remove.exec();
        return;
    }

    auto& analysis = prepared ("INSERT OR REPLACE INTO analyses (track, data) VALUES (?, ?)");
    analysis.bind (1, saved.id);
    bindBytes (analysis, 2, pack (*saved.analysis));
    analysis.exec();
}

void Store::saveCrate (CrateEntry& entry, const Catalog& before)
{
    auto& c = entry.crate;
    auto& save = prepared ("INSERT INTO crates (id, parent, kind, name, rule, position) VALUES (?, ?, ?, ?, ?, ?) "
                           "ON CONFLICT (id) DO UPDATE SET parent = excluded.parent, kind = excluded.kind, name = excluded.name, rule = excluded.rule, "
                           "position = excluded.position");
    if (c.id != 0)  save.bind (1, c.id);
    else            save.bind (1);
    save.bind (2, c.parent);
    save.bind (3, (int) c.kind);
    save.bind (4, c.name);
    save.bind (5, c.rule);
    save.bind (6, c.position);
    save.exec();
    if (c.id == 0) c.id = database.getLastInsertRowid();

    const auto old = before.crates.find (c.id);
    const std::vector<TrackId> none;
    const auto& had = old != before.crates.end() ? old->second.tracks : none;
    const auto same = (std::size_t) (std::mismatch (had.begin(), had.end(), entry.tracks.begin(), entry.tracks.end()).first - had.begin());

    if (same < had.size())
    {
        auto& remove = prepared ("DELETE FROM crate_tracks WHERE crate = ? AND position >= ?");
        remove.bind (1, c.id);
        remove.bind (2, (std::int64_t) same);
        remove.exec();
    }

    for (auto i = same; i < entry.tracks.size(); ++i)
    {
        auto& add = prepared ("INSERT INTO crate_tracks (crate, position, track) VALUES (?, ?, ?)");
        add.bind (1, c.id);
        add.bind (2, (std::int64_t) i);
        add.bind (3, entry.tracks[i]);
        add.exec();
    }
}

void Store::addPlay (const Played& played, const Track& after)
{
    SQLite::Transaction transaction (database);

    auto& add = prepared ("INSERT INTO plays (track, at, seconds_heard, set_name, artist, title) VALUES (?, ?, ?, ?, ?, ?)");
    add.bind (1, played.track);
    add.bind (2, played.at);
    add.bind (3, played.secondsHeard);
    add.bind (4, played.set);
    add.bind (5, after.artist);
    add.bind (6, after.title);
    add.exec();

    auto& count = prepared ("UPDATE tracks SET last_played_at = ?, play_count = ? WHERE id = ?");
    count.bind (1, after.lastPlayedAt);
    count.bind (2, after.playCount);
    count.bind (3, after.id);
    count.exec();

    transaction.commit();
}

std::vector<Played> Store::history (int limit)
{
    auto& rows = prepared ("SELECT track, at, seconds_heard, set_name, artist, title FROM plays ORDER BY at DESC, id DESC LIMIT ?");
    rows.bind (1, limit > 0 ? limit : -1);

    std::vector<Played> result;
    while (rows.executeStep())
        result.push_back ({ rows.getColumn (0).getInt64(), rows.getColumn (1).getInt64(), rows.getColumn (2).getDouble(),
                            rows.getColumn (3).getString(), rows.getColumn (4).getString(), rows.getColumn (5).getString() });
    rows.reset();
    return result;
}
}
