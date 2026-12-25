#include "SeratoLibrary.h"
#include "SeratoRecords.h"
#include "XmlReader.h"
#include "base/Text.h"
#include "library/Files.h"
#include <algorithm>
#include <fstream>
#include <iterator>
#include <unordered_map>

namespace spritz::library
{
namespace
{
namespace fs = std::filesystem;

std::optional<std::string> contentOf (const fs::path& file)
{
    std::ifstream stream (file, std::ios::binary);
    if (! stream) return {};
    return std::string (std::istreambuf_iterator<char> (stream), {});
}

/** Paths in Serato's files are relative to the drive that they are on, which isn't written anywhere. */
class Drive
{
public:
    Drive (const fs::path& seratoFolder, const std::vector<std::string>& samples)
    {
        const auto parent = seratoFolder.parent_path();
        candidates = { fromPath (seratoFolder.root_path()), fromPath (parent) };
        // On another drive the folder is at the top. The one of the system's drive is in Music.
        if (parent.filename() != "Music") std::swap (candidates[0], candidates[1]);

        std::array<int, 2> found {};
        for (std::size_t i = 0; i < samples.size() && i < 200; ++i)
            for (std::size_t c = 0; c < 2; ++c) if (fileExists (joined (candidates[c], samples[i]))) ++found[c];
        root = found[1] > found[0] ? candidates[1] : candidates[0];
    }

    std::string operator() (const std::string& path) const { return joined (root, path); }

private:
    static std::string joined (const std::string& root, const std::string& path)
    {
        if (path.starts_with ('/') || (path.size() > 1 && path[1] == ':')) return path;
        return root.ends_with ('/') ? root + path : root + "/" + path;
    }

    std::array<std::string, 2> candidates;
    std::string root;
};

Track trackFrom (std::string_view record)
{
    Track t;
    std::string grouping;

    forEachRecord (record, {}, [&] (const SeratoRecord& r)
    {
        if (r.tag == "pfil")        t.path = r.text();
        else if (r.tag == "tsng")   t.title = r.text();
        else if (r.tag == "tart")   t.artist = r.text();
        else if (r.tag == "talb")   t.album = r.text();
        else if (r.tag == "tgen")   t.genre = r.text();
        else if (r.tag == "tcom")   t.comment = r.text();
        else if (r.tag == "tgrp")   grouping = r.text();
        else if (r.tag == "tlbl")   t.label = r.text();
        else if (r.tag == "tkey")   t.fileKey = r.text();
        else if (r.tag == "ttyr")   t.year = std::clamp (toInt (r.text()), 0, 9999);
        else if (r.tag == "tbpm")   t.fileBpm = toReal (r.text());
        else if (r.tag == "tlen")   t.seconds = secondsFromClock (r.text());
        else if (r.tag == "uadd")   t.addedAt = r.number();
        else if (r.tag == "ulbl")   t.color = r.number() & 0xffffff;
    });

    if (! grouping.empty()) t.tags.push_back (std::move (grouping));
    return t;
}

/** "House%%Deep" is the crate Deep in the crate House. */
std::vector<std::string> crateNames (std::string_view stem)
{
    std::vector<std::string> names;
    while (! stem.empty())
    {
        const auto end = std::min (stem.find ("%%"), stem.size());
        if (end > 0) names.emplace_back (stem.substr (0, end));
        stem.remove_prefix (std::min (end + 2, stem.size()));
    }
    return names;
}

struct CrateFile { Collection::List list; std::vector<std::string> paths; };

void readCrates (const fs::path& folder, std::string_view extension, std::vector<CrateFile>& crates, std::vector<std::string>& problems)
{
    std::vector<fs::path> files;
    std::error_code problem;
    for (fs::directory_iterator at (folder, problem), end; ! problem && at != end; at.increment (problem))
        if (fromPath (at->path().extension()) == extension && ! fromPath (at->path().filename()).starts_with ('.')) files.push_back (at->path());
    std::sort (files.begin(), files.end());

    for (auto& file : files)
    {
        const auto content = contentOf (file);
        auto names = crateNames (fileStem (fromPath (file)));
        if (names.empty()) continue;
        if (! content) { problems.push_back (quoteText (fromPath (file)) + " can't be read"); continue; }

        CrateFile crate;
        crate.list.name = std::move (names.back());
        names.pop_back();
        crate.list.folders = std::move (names);

        const auto isWhole = forEachRecord (*content, "otrk", [&] (const SeratoRecord& r)
        {
            if (r.tag == "otrk") forEachRecord (r.content, {}, [&] (const SeratoRecord& inner) { if (inner.tag == "ptrk") crate.paths.push_back (inner.text()); });
        });
        if (! isWhole) problems.push_back ("The crate " + quoteText (crate.list.name) + " is damaged. What could be read of it was.");
        crates.push_back (std::move (crate));
    }
}
}

double secondsFromClock (std::string_view text)
{
    double seconds = 0;
    for (;;)
    {
        const auto colon = text.find (':');
        seconds = seconds * 60 + toReal (text.substr (0, colon));
        if (colon == std::string_view::npos) return seconds;
        text.remove_prefix (colon + 1);
    }
}

Result<Collection> readSeratoFolder (const std::string& folder)
{
    const auto root = fs::absolute (toPath (folder));
    Collection result;
    result.source = "Serato";

    const auto database = contentOf (root / "database V2");
    std::vector<CrateFile> crates;
    readCrates (root / "Subcrates", ".crate", crates, result.problems);
    const auto numPlain = crates.size();
    readCrates (root / "Smart Crates", ".scrate", crates, result.problems);
    if (! database && crates.empty()) return Error { quoteText (folder) + " has no library of Serato in it. Choose the folder that is called _Serato_, usually in Music." };
    if (crates.size() > numPlain) result.problems.push_back ("The rules of smart crates can't be read. They were imported as crates with the tracks they have now.");

    if (database)
    {
        const auto isWhole = forEachRecord (*database, "otrk", [&] (const SeratoRecord& r)
        {
            if (r.tag != "otrk") return;
            auto track = trackFrom (r.content);
            if (! track.path.empty()) result.tracks.push_back (std::move (track));
        });
        if (! isWhole) result.problems.push_back ("The database of Serato is damaged. What could be read of it was.");
    }
    else result.problems.push_back ("There is no \"database V2\", so only what is in crates was imported.");

    std::unordered_map<std::string, int> places;
    for (int i = 0; i < (int) result.tracks.size(); ++i) places.emplace (pathKey (result.tracks[(std::size_t) i].path), i);

    // Crates can have tracks that aren't in the database.
    for (auto& crate : crates)
    {
        for (auto& path : crate.paths)
        {
            const auto [place, isNew] = places.emplace (pathKey (path), (int) result.tracks.size());
            if (isNew) { Track t; t.path = path; result.tracks.push_back (std::move (t)); }
            crate.list.tracks.push_back (place->second);
        }

        // In Serato a crate can hold tracks and crates. Here only folders hold crates, so it becomes one with
        // a crate of the same name in it.
        auto inside = crate.list.folders;
        inside.push_back (crate.list.name);
        if (std::any_of (crates.begin(), crates.end(), [&] (auto& other) { return other.list.folders.size() >= inside.size()
                                                                                  && std::equal (inside.begin(), inside.end(), other.list.folders.begin()); }))
            crate.list.folders = std::move (inside);
    }
    for (auto& crate : crates) result.lists.push_back (std::move (crate.list));

    std::vector<std::string> samples;
    for (auto& track : result.tracks) samples.push_back (track.path);
    const Drive drive (root, samples);
    for (auto& track : result.tracks) track.path = drive (track.path);
    return result;
}
}
