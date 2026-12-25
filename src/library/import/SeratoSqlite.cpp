#include "SeratoLibrary.h"
#include "XmlReader.h"
#include "base/Text.h"
#include "library/Files.h"
#include "library/Schema.h"
#include <SQLiteCpp/Statement.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <unordered_map>

namespace spritz::library
{
namespace
{
namespace fs = std::filesystem;

/** The only version of the format that has been looked at. */
constexpr int knownVersion = 202;

/** The database with the log that belongs to it, in a folder of its own that goes away again. */
class TemporaryCopy
{
public:
    explicit TemporaryCopy (const fs::path& original)
    {
        const auto unique = std::to_string (std::chrono::steady_clock::now().time_since_epoch().count());
        folder = fs::temp_directory_path() / ("spritz-serato-" + unique);
        fs::create_directories (folder);
        file = folder / "library.sqlite";
        fs::copy_file (original, file);

        auto log = original;
        log += "-wal";
        std::error_code ignored;
        if (fs::exists (log, ignored)) fs::copy_file (log, folder / "library.sqlite-wal");
    }

    ~TemporaryCopy()
    {
        std::error_code ignored;
        fs::remove_all (folder, ignored);
    }

    TemporaryCopy (const TemporaryCopy&) = delete;
    TemporaryCopy& operator= (const TemporaryCopy&) = delete;

    fs::path folder, file;
};

/** Where paths of a location begin: at the top of the system's drive unless it says something else. */
std::string rootOf (const std::string& location, const fs::path& file)
{
    if (location.empty()) return fromPath (file.root_path());
    return location.ends_with ('/') ? location : location + "/";
}
}

Result<Collection> readSeratoSqlite (const std::string& file)
{
    Collection result;
    result.source = "Serato";

    try
    {
        const auto original = fs::absolute (toPath (file));
        const TemporaryCopy copy (original);
        auto database = connect (fromPath (copy.file));
        if (const auto version = schemaVersion (database); version != knownVersion)
            result.problems.push_back ("This library is from a version of Serato that Spritz DJ doesn't know (format " + std::to_string (version) + "), so something may be missing.");

        std::unordered_map<std::int64_t, int> places;
        SQLite::Statement assets (database, "SELECT asset.id, portable_id, coalesce (location.path, ''), name, artist, album, genre, comments, label, key, year, bpm, "
                                            "length_ms, rating, color, time_added, dj_play_count FROM asset LEFT JOIN location ON location.id = location_id ORDER BY asset.id");
        while (assets.executeStep())
        {
            const auto text = [&] (int column) { return assets.getColumn (column).getString(); };
            Track t;
            const auto path = text (1);
            if (path.empty()) continue;
            t.path = path.starts_with ('/') || (path.size() > 1 && path[1] == ':') ? path : rootOf (text (2), original) + path;
            t.title = text (3);
            t.artist = text (4);
            t.album = text (5);
            t.genre = text (6);
            t.comment = text (7);
            t.label = text (8);
            t.fileKey = text (9);
            t.year = std::clamp (toInt (text (10)), 0, 9999);
            t.fileBpm = assets.getColumn (11).getDouble();
            t.seconds = assets.getColumn (12).getDouble() / 1000;
            t.rating = std::clamp ((int) std::lround (assets.getColumn (13).getDouble() * 5), 0, 5);
            t.color = (std::uint32_t) assets.getColumn (14).getInt64() & 0xffffff;
            t.addedAt = assets.getColumn (15).getInt64();
            t.playCount = std::max (0, assets.getColumn (16).getInt());
            places[assets.getColumn (0).getInt64()] = (int) result.tracks.size();
            result.tracks.push_back (std::move (t));
        }

        struct Container { std::int64_t parent; std::string name; bool isCrate; };
        std::map<std::int64_t, Container> containers;
        SQLite::Statement names (database, "SELECT id, coalesce (parent_id, 0), name, type FROM container ORDER BY list_order, id");
        std::vector<std::int64_t> order;
        while (names.executeStep())
        {
            order.push_back (names.getColumn (0).getInt64());
            containers[order.back()] = { names.getColumn (1).getInt64(), names.getColumn (2).getString(), names.getColumn (3).getInt() == 1 };
        }

        SQLite::Statement content (database, "SELECT asset_id FROM container_asset JOIN location_container ON location_container.id = location_container_id "
                                             "WHERE container_id = ? ORDER BY list_order, container_asset.id");
        for (const auto id : order)
        {
            if (! containers[id].isCrate) continue;
            Collection::List list;
            list.name = containers[id].name;

            // The outermost container is the library itself.
            for (auto parent = containers[id].parent; list.folders.size() < 100;)
            {
                const auto found = containers.find (parent);
                if (found == containers.end() || found->second.parent == 0) break;
                list.folders.insert (list.folders.begin(), found->second.name);
                parent = found->second.parent;
            }
            if (std::any_of (containers.begin(), containers.end(), [&] (auto& c) { return c.second.isCrate && c.second.parent == id; })) list.folders.push_back (list.name);

            content.reset();
            content.bind (1, id);
            while (content.executeStep())
                if (const auto place = places.find (content.getColumn (0).getInt64()); place != places.end()) list.tracks.push_back (place->second);
            result.lists.push_back (std::move (list));
        }
    }
    catch (const std::exception& e)
    {
        if (! result.tracks.empty())
        {
            result.problems.push_back ("The database of Serato is damaged. What could be read of it was.");
            return result;
        }
        return Error { quoteText (file) + " can't be read: " + e.what() };
    }

    return result;
}
}
