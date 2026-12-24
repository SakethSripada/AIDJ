#include "CueAlignment.h"
#include "Files.h"
#include "LibraryImpl.h"
#include "base/Text.h"
#include <algorithm>
#include <cmath>

namespace aidj::library
{
namespace
{
std::string nameOf (const Track& t)
{
    return quoteText (shortened (t.title.empty() ? fileName (t.path) : t.title));
}

/** Whether a grid that is locked would stay where it is, give or take what nobody can hear. */
bool isSameGrid (const BeatGrid& a, const BeatGrid& b, double seconds)
{
    if (a.beatsPerBar != b.beatsPerBar) return false;
    for (double beat = 0, end = a.beatAt (seconds); beat <= end; beat += 16)
        if (std::abs (a.secondsAt (beat) - b.secondsAt (beat)) > 0.005) return false;
    return true;
}
}

Status Library::update (const Track& edited)
{
    return impl->editTrack (edited.id, "edited " + nameOf (edited), [&] (Track& t, Entry&) -> Result<bool>
    {
        const auto before = t;
        for (auto text : { &Track::title, &Track::artist, &Track::album, &Track::genre, &Track::comment, &Track::label }) t.*text = edited.*text;
        t.year = std::clamp (edited.year, 0, 9999);
        t.rating = std::clamp (edited.rating, 0, 5);
        t.color = edited.color & 0xffffff;
        t.gridIsLocked = edited.gridIsLocked;

        t.tags.clear();
        for (auto& tag : edited.tags)
            if (! tag.empty() && std::find (t.tags.begin(), t.tags.end(), tag) == t.tags.end()) t.tags.push_back (tag);

        t.cues = edited.cues;
        std::stable_sort (t.cues.begin(), t.cues.end(), [] (auto& a, auto& b) { return a.slot < b.slot; });

        return ! isSame (before, t);
    });
}

Status Library::setAnalysis (TrackId id, std::shared_ptr<const TrackAnalysis> analysis)
{
    return impl->editTrack (id, {}, [&] (Track& t, Entry& flags) -> Result<bool>
    {
        if (analysis != nullptr && t.gridIsLocked && t.analysis != nullptr && t.analysis->grid.isValid())
        {
            if (! isSameGrid (t.analysis->grid, analysis->grid, analysis->seconds))
                return Error { "The grid of " + nameOf (t) + " is locked, and this analysis has another one. Unlock it to replace it." };
            auto withLockedGrid = std::make_shared<TrackAnalysis> (*analysis);
            withLockedGrid->grid = t.analysis->grid;
            analysis = std::move (withLockedGrid);
        }

        t.analysis = analysis;
        if (analysis == nullptr) return true;
        if (analysis->seconds > 0) t.seconds = analysis->seconds;

        // Only once: later, a difference comes from a person who moved the grid.
        if (! flags.cuesAreAligned) alignCues (t);
        flags.cuesAreAligned = true;
        return true;
    });
}

Status Library::setGrid (TrackId id, const BeatGrid& grid)
{
    const auto track = find (id);
    return impl->editTrack (id, "changed the grid of " + (track != nullptr ? nameOf (*track) : "a track"), [&] (Track& t, Entry&) -> Result<bool>
    {
        if (t.gridIsLocked)             return Error { "The grid of " + nameOf (t) + " is locked. Unlock it to change it." };
        if (! grid.isValid())           return Error { "A grid needs at least two beats, in order." };
        if (t.analysis == nullptr)      return Error { nameOf (t) + " hasn't been analyzed yet, so there is no grid to change." };
        if (t.analysis->grid == grid)   return false;

        auto changed = std::make_shared<TrackAnalysis> (*t.analysis);
        changed->grid = grid;
        changed->gridConfidence = 1;
        t.analysis = std::move (changed);
        return true;
    });
}

Status Library::setHasStems (TrackId id, bool hasStems)
{
    return impl->editTrack (id, {}, [&] (Track& t, Entry&) -> Result<bool> { return std::exchange (t.hasStems, hasStems) != hasStems; });
}

Status Library::remove (TrackId id)
{
    {
        const std::scoped_lock lock (impl->writing);
        const auto* old = impl->catalog.find (id);
        if (old == nullptr) return Error { "There is no track t" + std::to_string (id) + " in the library." };

        Change change { "removed " + nameOf (*old->track), {}, {} };
        Batch batch;
        batch.removedTracks.push_back (id);
        for (auto& [crate, entry] : impl->catalog.crates)
        {
            if (std::find (entry.tracks.begin(), entry.tracks.end(), id) == entry.tracks.end()) continue;
            batch.crates.push_back (entry);
            std::erase (batch.crates.back().tracks, id);
        }

        if (auto done = impl->commit (std::move (batch), &change); ! done) return done;
        impl->remember (std::move (change));
    }

    impl->notify ({ id });
    return Ok();
}

Status Library::relocate (TrackId id, const std::string& newPath)
{
    if (! fileExists (newPath)) return Error { "There is no file " + quoteText (newPath) + "." };

    const auto track = find (id);
    return impl->editTrack (id, "changed the file of " + (track != nullptr ? nameOf (*track) : "a track"), [&] (Track& t, Entry&) -> Result<bool>
    {
        if (const auto* other = impl->catalog.findPath (newPath); other != nullptr && other->track->id != id)
            return Error { "That file is already in the library, as " + nameOf (*other->track) + " (t" + std::to_string (other->track->id) + ")." };

        const auto changes = t.path != newPath || t.isMissing;
        t.path = newPath;
        t.isMissing = false;
        return changes;
    });
}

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

    std::vector<TrackId> changed;
    {
        const std::scoped_lock lock (impl->writing);
        Batch batch;
        for (auto [id, isMissing] : news)
            if (const auto* entry = impl->catalog.find (id))
            {
                auto track = std::make_shared<Track> (*entry->track);
                track->isMissing = isMissing;
                batch.tracks.push_back (Entry (std::move (track), entry->cuesAreAligned));
                changed.push_back (id);
            }
        if (! impl->commit (std::move (batch), nullptr)) return missing;
    }

    if (! changed.empty()) impl->notify (changed);
    return missing;
}

void Library::notePlayed (const Played& played)
{
    {
        const std::scoped_lock lock (impl->writing);
        const auto* entry = impl->catalog.find (played.track);
        if (entry == nullptr) return;

        auto track = std::make_shared<Track> (*entry->track);
        ++track->playCount;
        track->lastPlayedAt = std::max (track->lastPlayedAt, played.at);

        // A note in the history isn't worth stopping the music for; the counts in memory go on without the disk.
        try                                 { impl->store.addPlay (played, *track); }
        catch (const SQLite::Exception&)    {}

        auto changed = *entry;
        changed.track = std::move (track);
        const std::unique_lock readingLock (impl->reading);
        impl->catalog.put (std::move (changed));
    }

    impl->notify ({ played.track });
}
}
