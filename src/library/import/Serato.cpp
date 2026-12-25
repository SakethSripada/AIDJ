#include "SeratoLibrary.h"
#include "SeratoTags.h"
#include "base/Text.h"
#include "library/Files.h"
#include <cstdlib>

namespace spritz::library
{
namespace
{
namespace fs = std::filesystem;

/** The folder itself, or one in it where Serato keeps things, so that choosing the folder above also works. */
Result<Collection> readFrom (const std::string& folder)
{
    const auto root = toPath (folder);
    std::error_code ignored;

    for (const auto& place : { root, root / "_Serato_" })
        if (fs::exists (place / "database V2", ignored) || fs::exists (place / "Subcrates", ignored)) return readSeratoFolder (fromPath (place));
    for (const auto& place : { root, root / "Library" })
        for (const auto* name : { "master.sqlite", "root.sqlite" })
            if (fs::exists (place / name, ignored)) return readSeratoSqlite (fromPath (place / name));
    return readSeratoFolder (folder);
}

/** Serato 4 has its library elsewhere and writes the old files only when it is closed. */
bool isOutOfDate (const std::string& folder)
{
    const auto* home = std::getenv ("HOME");
    if (home == nullptr) return false;
    std::error_code problem;
    const auto newer = fs::last_write_time (toPath (home) / "Library/Application Support/Serato/Library/master.sqlite", problem);
    if (problem) return false;
    const auto older = fs::last_write_time (toPath (folder) / "database V2", problem);
    return ! problem && newer - older > std::chrono::hours (24);
}
}

ImportReport importSerato (Library& library, const std::string& folder, const std::function<bool (double)>& keepGoing)
{
    auto collection = readFrom (folder);
    if (! collection) return { 0, 0, 0, 0, { collection.error().message } };
    if (isOutOfDate (folder)) collection->problems.push_back ("Serato has been used since these files were written. Close Serato and import again to get everything.");

    for (std::size_t i = 0; i < collection->tracks.size(); ++i)
    {
        if (keepGoing && i % 16 == 0 && ! keepGoing (0.7 * (double) i / (double) collection->tracks.size())) return { 0, 0, 0, 0, { "The import was stopped." } };
        auto& track = collection->tracks[i];
        if (! fileExists (track.path)) continue;

        auto marks = readSeratoTags (track.path);
        if (! marks) { collection->problems.push_back (marks.error().message); continue; }
        track.cues = std::move (marks->cues);
        track.fileGrid = std::move (marks->grid);
        // White is what Serato writes when no color was chosen.
        if (marks->color && *marks->color != 0xffffff) track.color = *marks->color;
        if (track.color == 0xffffff) track.color = 0;
    }

    return library.merge (*collection, [&] (double part) { return ! keepGoing || keepGoing (0.7 + 0.3 * part); });
}
}
