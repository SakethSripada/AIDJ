#include "Files.h"
#include "LibraryImpl.h"
#include "base/Text.h"
#include <unordered_set>

/** Keeping up with files that are moved, added and deleted by other programs. */
namespace spritz::library
{
int Library::relocateFolder (const std::string& oldPrefix, const std::string& newPrefix)
{
    const auto withoutSlash = [] (std::string text) { while (text.size() > 1 && (text.back() == '/' || text.back() == '\\')) text.pop_back(); return text; };
    const auto from = withoutSlash (oldPrefix), to = withoutSlash (newPrefix);
    if (from.empty() || to.empty()) return 0;

    // Looking for files takes long, so it is done before anything is held up.
    std::vector<std::pair<TrackId, std::string>> moves;
    for (auto& match : search ({}).items)
    {
        const auto& t = *match.track;
        const auto isInside = t.path.size() > from.size() && pathKey (t.path.substr (0, from.size())) == pathKey (from)
                           && (from.back() == '/' || t.path[from.size()] == '/' || t.path[from.size()] == '\\');
        if (! isInside) continue;
        auto path = to + (from.back() == '/' ? "/" : "") + t.path.substr (from.size());
        if (fileExists (path)) moves.emplace_back (t.id, std::move (path));
    }

    std::vector<TrackId> changed;
    {
        const std::scoped_lock lock (impl->writing);
        Batch batch;
        for (auto& [id, path] : moves)
        {
            const auto* entry = impl->catalog.find (id);
            if (entry == nullptr || impl->catalog.findPath (path) != nullptr) continue;
            auto track = std::make_shared<Track> (*entry->track);
            track->path = path;
            track->isMissing = false;
            batch.tracks.push_back (Entry (std::move (track), entry->cuesAreAligned));
            changed.push_back (id);
        }

        Change change { "moved " + std::to_string (changed.size()) + " tracks to " + quoteText (to), {}, {} };
        if (! impl->commit (std::move (batch), &change)) return 0;
        impl->remember (std::move (change));
    }

    if (! changed.empty()) impl->notify (changed);
    return (int) changed.size();
}

Status Library::Impl::markMissing (const std::vector<std::pair<TrackId, bool>>& news)
{
    std::vector<TrackId> changed;
    {
        const std::scoped_lock lock (writing);
        Batch batch;
        for (auto [id, isMissing] : news)
            if (const auto* entry = catalog.find (id))
            {
                auto track = std::make_shared<Track> (*entry->track);
                track->isMissing = isMissing;
                batch.tracks.push_back (Entry (std::move (track), entry->cuesAreAligned));
                changed.push_back (id);
            }
        if (auto done = commit (std::move (batch), nullptr); ! done) return done;
    }

    if (! changed.empty()) notify (changed);
    return Ok();
}

int Library::findMissing (const std::function<bool (double)>& keepGoing)
{
    const auto all = search ({}).items;
    std::vector<std::pair<TrackId, bool>> news;
    int missing = 0;

    for (std::size_t i = 0; i < all.size(); ++i)
    {
        if (i % 64 == 0 && keepGoing && ! keepGoing ((double) i / (double) all.size())) break;
        const auto& t = *all[i].track;
        const auto isMissing = ! fileExists (t.path);
        if (isMissing) ++missing;
        if (isMissing != t.isMissing) news.emplace_back (t.id, isMissing);
    }

    (void) impl->markMissing (news);            // if it can't be saved, the next look finds the same
    return missing;
}

ImportReport Library::rescan (const std::string& folder, const std::function<bool (double)>& keepGoing)
{
    std::error_code problem;
    const auto root = fromPath (std::filesystem::absolute (toPath (folder), problem).lexically_normal());
    if (! std::filesystem::is_directory (toPath (root), problem))
        return { 0, 0, 0, 0, { "The folder " + quoteText (folder) + " isn't there. If it is on a drive, connect that first." } };

    // One look at the folder is much quicker than asking for each file, and most are where they were.
    const auto files = audioFilesIn ({ root });
    std::unordered_set<std::string> present;
    for (auto& file : files) present.insert (pathKey (file));

    std::vector<std::pair<TrackId, bool>> news;
    for (auto& match : search ({}).items)
    {
        const auto& t = *match.track;
        if (t.isMissing || ! isInFolder (t.path, root) || present.contains (pathKey (t.path))) continue;
        if (! fileExists (t.path)) news.emplace_back (t.id, true);
    }

    // Marked before anything is added, so that a file that turns up elsewhere is recognized as the one that went.
    const auto marked = impl->markMissing (news);
    if (! marked) return { 0, 0, 0, 0, { marked.error().message } };

    auto report = add (files, keepGoing);
    report.missing = 0;
    for (auto& match : search ({}).items) if (match.track->isMissing && isInFolder (match.track->path, root)) ++report.missing;
    return report;
}
}
