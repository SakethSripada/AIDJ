#include "CueAlignment.h"
#include "Files.h"
#include "Folding.h"
#include "LibraryImpl.h"
#include "analysis/Analyzer.h"
#include "base/Text.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace spritz::library
{
namespace
{
/** Between two of these others can change the library. */
constexpr std::size_t tracksAtOnce = 200;
constexpr std::size_t mostProblems = 100;
constexpr std::size_t deepestFolder = 50;       // of imported crates; only a damaged file has more

void addProblem (ImportReport& report, std::string text)
{
    if (report.problems.size() < mostProblems)          report.problems.push_back (std::move (text));
    else if (report.problems.size() == mostProblems)    report.problems.push_back ("And more.");
}

/** Names of files are often "Artist - Title". */
void nameAfterFile (Track& t)
{
    if (! t.title.empty()) return;
    t.title = fileStem (t.path);
    if (! isUtf8 (t.title)) t.title = fromLatin1 (t.title);
    if (! t.artist.empty()) return;
    if (const auto dash = t.title.find (" - "); dash != std::string::npos && dash > 0)
    {
        t.artist = t.title.substr (0, dash);
        t.title.erase (0, dash + 3);
    }
}

void fillIn (std::string& known, const std::string& given)      { if (known.empty()) known = given; }
void fillIn (int& known, int given)                             { if (known == 0) known = given; }
void fillIn (double& known, double given)                       { if (known == 0) known = given; }

/** Numbers from damaged files. Anything can be in there, and it would be in the way of sorting and drawing. */
Track withPlausibleNumbers (Track t)
{
    constexpr double longest = 7 * 86400;
    const auto isTime = [&] (double seconds) { return seconds >= 0 && seconds <= longest; };       // false for NaN
    if (! isTime (t.seconds))                   t.seconds = 0;
    if (! (t.fileBpm > 0 && t.fileBpm < 1000))  t.fileBpm = 0;
    if (t.addedAt < 0 || t.addedAt > secondsNow() + 86400) t.addedAt = 0;
    std::erase_if (t.cues, [&] (auto& c) { return ! isTime (c.seconds) || ! isTime (c.loopSeconds); });
    return t;
}

/** What is known here stays: a person may have corrected it since the other library was last used. */
bool fillIn (Track& known, const Track& given)
{
    const auto before = known;
    for (auto text : { &Track::title, &Track::artist, &Track::album, &Track::genre, &Track::comment, &Track::label, &Track::fileKey })
        fillIn (known.*text, given.*text);
    fillIn (known.year, given.year);
    fillIn (known.rating, given.rating);
    fillIn (known.seconds, given.seconds);
    fillIn (known.fileBpm, given.fileBpm);
    if (known.color == 0)               known.color = given.color;
    if (known.tags.empty())             known.tags = given.tags;
    if (known.cues.empty())             known.cues = given.cues;
    if (! known.fileGrid.isValid())     known.fileGrid = given.fileGrid;
    known.playCount = std::max (known.playCount, given.playCount);
    known.lastPlayedAt = std::max (known.lastPlayedAt, given.lastPlayedAt);
    if (given.addedAt > 0)              known.addedAt = std::min (known.addedAt, given.addedAt);

    return ! isSame (before, known);
}

void takeTags (Track& track, analysis::TagData&& tags)
{
    track.title = std::move (tags.title);
    track.artist = std::move (tags.artist);
    track.album = std::move (tags.album);
    track.genre = std::move (tags.genre);
    track.comment = std::move (tags.comment);
    track.label = std::move (tags.label);
    track.fileKey = std::move (tags.key);
    track.year = tags.year;
    track.fileBpm = tags.bpm;
    track.seconds = tags.seconds;
}

/** The known track with what the other library adds to it, or nothing if that is nothing. */
std::optional<Entry> withMore (const Entry& known, Track given, bool isThere)
{
    auto track = std::make_shared<Track> (*known.track);
    given.analysis = track->analysis;
    alignCues (given);

    // Cues that were set here are right already, and must not move with the other program's grid.
    const auto areOurOwn = ! track->cues.empty() && ! track->fileGrid.isValid();
    const auto isBack = isThere && track->isMissing && pathKey (track->path) == pathKey (given.path);
    if (isBack) track->isMissing = false;
    if (! fillIn (*track, given) && ! isBack) return {};
    const auto areAligned = known.cuesAreAligned || areOurOwn || track->analysis != nullptr;
    return Entry (std::move (track), areAligned);
}

/** How many folders two paths have in common, counted from the file upward. */
int commonFolders (std::string_view a, std::string_view b)
{
    int count = 0;
    for (;; ++count)
    {
        const auto left = a.find_last_of ("/\\"), right = b.find_last_of ("/\\");
        if (left == std::string_view::npos || right == std::string_view::npos) return count;
        a = a.substr (0, left);
        b = b.substr (0, right);
        if (pathKey (fileName (a)) != pathKey (fileName (b))) return count;
    }
}

/** Finds a file again that has been moved: the same name and length. Of several, it is the one whose folders have
    the most in common, and none if that isn't clear. Call with the library locked for writing. */
class ByName
{
public:
    explicit ByName (const Catalog& c) : catalog (c)
    {
        known.reserve (catalog.entries().size());
        for (auto& e : catalog.entries()) known.emplace (pathKey (fileName (e.track->path)), e.track->id);
    }

    /** With `onlyLost`, among the tracks whose files aren't where they were. */
    TrackId find (const Track& wanted, bool onlyLost) const
    {
        TrackId best = 0;
        int most = -1;
        const auto [first, last] = known.equal_range (pathKey (fileName (wanted.path)));
        for (auto it = first; it != last; ++it)
        {
            const auto* entry = catalog.find (it->second);      // as it is now, because it may have been found already
            if (entry == nullptr || std::abs (entry->track->seconds - wanted.seconds) > 1.5) continue;
            const auto& t = *entry->track;
            if (onlyLost && ! t.isMissing && fileExists (t.path)) continue;

            const auto common = commonFolders (t.path, wanted.path);
            if (common == most) best = 0;
            if (common > most) { best = t.id; most = common; }
        }
        return best;
    }

private:
    const Catalog& catalog;
    std::unordered_multimap<std::string, TrackId> known;
};
}

ImportReport Library::add (const std::vector<std::string>& paths, const std::function<bool (double)>& keepGoing)
{
    ImportReport report;
    const auto files = audioFilesIn (paths);
    std::optional<ByName> byName;               // made when the first new file turns up
    Change change;
    std::vector<TrackId> changed;
    TagReader readTags;
    {
        const std::scoped_lock lock (impl->writing);
        readTags = impl->readTags;
    }

    for (std::size_t start = 0; start < files.size(); start += tracksAtOnce)
    {
        const auto end = std::min (start + tracksAtOnce, files.size());
        std::vector<std::shared_ptr<Track>> found;
        auto wasStopped = false;

        for (auto i = start; i < end && ! wasStopped; ++i)
        {
            if (keepGoing && ! keepGoing ((double) i / (double) files.size())) { wasStopped = true; break; }
            const auto known = findPath (files[i]);
            if (known != nullptr && ! known->isMissing) continue;
            if (! fileExists (files[i]))            { ++report.missing; addProblem (report, "There is no file " + quoteText (files[i])); continue; }
            if (! isAudioFile (toPath (files[i])))  { addProblem (report, quoteText (files[i]) + " isn't a kind of audio file that can be played"); continue; }

            auto track = std::make_shared<Track>();
            track->path = files[i];
            if (known == nullptr && readTags)
            {
                auto tags = readTags (files[i]);
                if (! tags) { addProblem (report, quoteText (files[i]) + ": " + tags.error().message); continue; }
                takeTags (*track, std::move (*tags));
            }
            nameAfterFile (*track);
            found.push_back (std::move (track));
        }

        {
            const std::scoped_lock lock (impl->writing);
            if (! found.empty() && ! byName) byName.emplace (impl->catalog);

            Batch batch;
            int added = 0, updated = 0;
            for (auto& track : found)
            {
                const auto* known = impl->catalog.findPath (track->path);
                if (known == nullptr) known = impl->catalog.find (byName->find (*track, true));
                const auto isTaken = known != nullptr && std::any_of (batch.tracks.begin(), batch.tracks.end(), [&] (auto& e) { return e.track->id == known->track->id; });

                if (known != nullptr && ! isTaken)
                {
                    auto back = std::make_shared<Track> (*known->track);
                    back->path = track->path;
                    back->isMissing = false;
                    batch.tracks.push_back (Entry (std::move (back), known->cuesAreAligned));
                    ++updated;
                }
                else
                {
                    track->addedAt = secondsNow();
                    batch.tracks.push_back (Entry (track));
                    ++added;
                }
            }

            if (auto done = impl->commit (std::move (batch), &change); ! done)
            {
                addProblem (report, done.error().message);
                break;
            }
            report.added += added;
            report.updated += updated;
        }
        if (wasStopped) break;
    }

    for (auto& [id, step] : change.tracks) changed.push_back (id);
    if (changed.empty()) return report;
    {
        const std::scoped_lock lock (impl->writing);
        const auto count = report.added > 0 ? report.added : report.updated;
        change.what = (report.added > 0 ? "added " : "found again ") + std::to_string (count) + (count == 1 ? " track" : " tracks");
        impl->remember (std::move (change));
    }
    impl->notify (changed);
    return report;
}

ImportReport Library::merge (const Collection& collection, const std::function<bool (double)>& keepGoing)
{
    ImportReport report;
    for (auto& problem : collection.problems) addProblem (report, problem);

    std::vector<TrackId> ids (collection.tracks.size());
    std::vector<bool> isThere (collection.tracks.size());
    std::optional<ByName> byName;
    Change change;
    TagReader readTags;
    {
        const std::scoped_lock lock (impl->writing);
        readTags = impl->readTags;
    }
    auto wasStopped = false;

    for (std::size_t start = 0; start < collection.tracks.size() && ! wasStopped; start += tracksAtOnce)
    {
        const auto end = std::min (start + tracksAtOnce, collection.tracks.size());
        std::unordered_map<std::size_t, analysis::TagData> tags;
        for (auto i = start; i < end; ++i)
        {
            const auto& given = collection.tracks[i];
            isThere[i] = fileExists (given.path);

            // A playlist tells little more than where the file is.
            const auto saysLittle = given.album.empty() && given.genre.empty() && given.fileKey.empty() && given.fileBpm == 0;
            if (isThere[i] && saysLittle && readTags && findPath (given.path) == nullptr)
                if (auto read = readTags (given.path)) tags.emplace (i, std::move (*read));
        }

        const std::scoped_lock lock (impl->writing);
        Batch batch;
        ImportReport part;
        std::unordered_map<std::string, std::vector<std::size_t>> newOnes;     // by path; the same file can be listed twice

        for (auto i = start; i < end; ++i)
        {
            const auto given = withPlausibleNumbers (collection.tracks[i]);
            const auto* known = impl->catalog.findPath (given.path);
            if (known == nullptr && ! isThere[i])
            {
                // The other library may be out of date while this one has found the file.
                if (! byName) byName.emplace (impl->catalog);
                known = impl->catalog.find (byName->find (given, false));
            }

            if (known != nullptr)
            {
                ids[i] = known->track->id;
                const auto isInBatch = std::any_of (batch.tracks.begin(), batch.tracks.end(), [&] (auto& e) { return e.track->id == ids[i]; });
                auto entry = isInBatch ? std::nullopt : withMore (*known, given, isThere[i]);
                if (! entry) continue;
                batch.tracks.push_back (std::move (*entry));
                ++part.updated;
                continue;
            }

            auto& sameFile = newOnes[pathKey (given.path)];
            sameFile.push_back (i);
            if (sameFile.size() > 1) continue;

            auto track = std::make_shared<Track> (given);
            if (const auto read = tags.find (i); read != tags.end())
            {
                takeTags (*track, std::move (read->second));
                fillIn (*track, given);
            }
            track->id = 0;
            track->isMissing = ! isThere[i];
            if (track->addedAt == 0) track->addedAt = secondsNow();
            nameAfterFile (*track);
            batch.tracks.push_back (Entry (std::move (track)));
            ++part.added;
            if (! isThere[i]) ++part.missing;
        }

        if (auto done = impl->commit (std::move (batch), &change); ! done)
        {
            addProblem (report, done.error().message);
            wasStopped = true;
            break;
        }
        report.added += part.added;
        report.updated += part.updated;
        report.missing += part.missing;
        for (auto& [path, places] : newOnes)
            if (const auto* entry = impl->catalog.findPath (collection.tracks[places[0]].path))
                for (const auto i : places) ids[i] = entry->track->id;

        wasStopped = keepGoing && ! keepGoing ((double) end / (double) collection.tracks.size());
    }

    if (! wasStopped) report.crates = impl->mergeLists (collection, ids, change, report);

    const auto hasChanged = ! change.tracks.empty() || ! change.crates.empty();
    {
        const std::scoped_lock lock (impl->writing);
        change.what = "imported " + (collection.source.empty() ? "a playlist" : collection.source);
        impl->remember (std::move (change));
    }
    if (hasChanged) impl->notify ({});
    return report;
}

int Library::Impl::mergeLists (const Collection& collection, const std::vector<TrackId>& ids, Change& change, ImportReport& report)
{
    const std::scoped_lock lock (writing);
    int made = 0;

    const auto findOrMake = [&] (CrateId parent, const std::string& name, Crate::Kind kind) -> CrateId
    {
        auto position = 0;
        for (auto& [id, entry] : catalog.crates)
        {
            if (entry.crate.parent != parent) continue;
            if (entry.crate.name == name && entry.crate.kind == kind) return id;
            position = std::max (position, entry.crate.position + 1);
        }

        Batch batch;
        batch.crates.push_back ({ { 0, parent, kind, name, {}, position, 0 }, {} });
        if (auto done = commit (std::move (batch), &change); ! done) { addProblem (report, done.error().message); return 0; }
        return catalog.crates.rbegin()->first;          // ids only go up
    };

    for (auto& list : collection.lists)
    {
        CrateId parent = 0;
        auto folders = list.folders;
        if (! collection.source.empty()) folders.insert (folders.begin(), collection.source);
        if (folders.size() > deepestFolder) folders.resize (deepestFolder);
        for (auto& folder : folders) parent = findOrMake (parent, folder, Crate::Kind::folder);

        const auto id = findOrMake (parent, list.name, Crate::Kind::crate);
        if (id == 0) continue;

        auto entry = catalog.crates[id];
        std::vector<TrackId> tracks;
        for (const auto index : list.tracks)
            if (index >= 0 && index < (int) ids.size() && ids[(std::size_t) index] > 0) tracks.push_back (ids[(std::size_t) index]);

        ++made;
        if (tracks == entry.tracks) continue;
        entry.tracks = std::move (tracks);
        Batch batch;
        batch.crates.push_back (std::move (entry));
        if (auto done = commit (std::move (batch), &change); ! done) addProblem (report, done.error().message);
    }

    return made;
}
}
