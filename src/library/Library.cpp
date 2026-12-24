#include "LibraryImpl.h"
#include "Codec.h"
#include "Files.h"
#include "Schema.h"
#include "base/Text.h"
#include <chrono>
#include <sqlite3.h>
#include <tuple>

namespace aidj::library
{
namespace
{
constexpr std::size_t mostUndoable = 100;

/** What undoing can bring back. How often a track was played is not part of it. */
constexpr auto editableMembers = std::tuple { &Track::path, &Track::title, &Track::artist, &Track::album, &Track::genre, &Track::comment,
                                              &Track::label, &Track::year, &Track::rating, &Track::color, &Track::tags, &Track::cues,
                                              &Track::gridIsLocked, &Track::isMissing, &Track::analysis, &Track::fileBpm, &Track::fileKey,
                                              &Track::fileGrid, &Track::addedAt, &Track::seconds };

/** Takes back what a change did to a track and leaves alone what has been changed since, such as its analysis. */
std::shared_ptr<Track> withoutStep (const Track& now, const Track& before, const Track& after)
{
    auto result = std::make_shared<Track> (now);
    std::apply ([&] (auto... member) { ((before.*member != after.*member ? (void) ((*result).*member = before.*member) : (void) 0), ...); }, editableMembers);
    return result;
}

Error saveError (const SQLite::Exception& e)
{
    if (e.getErrorCode() == SQLITE_FULL) return { "The library couldn't be saved because the disk is full. Nothing was changed." };
    return { std::string ("The library couldn't be saved, and nothing was changed: ") + e.what() };
}
}

bool isSame (const Track& a, const Track& b)
{
    return std::apply ([&] (auto... member) { return ((a.*member == b.*member) && ...); }, editableMembers)
        && a.hasStems == b.hasStems && a.playCount == b.playCount && a.lastPlayedAt == b.lastPlayedAt;
}

std::int64_t secondsNow()
{
    return std::chrono::duration_cast<std::chrono::seconds> (std::chrono::system_clock::now().time_since_epoch()).count();
}

Library::Library (std::unique_ptr<Impl> i) : impl (std::move (i)) {}
Library::~Library() = default;

Result<std::shared_ptr<Library>> Library::open (const std::string& file)
{
    const auto lookAtBackups = " Copies from the last days are in " + quoteText (Backups::folderFor (file)) + ".";

    try
    {
        std::error_code ignored;
        const auto path = toPath (file);
        if (path.has_parent_path()) std::filesystem::create_directories (path.parent_path(), ignored);

        if (std::filesystem::exists (path, ignored))
        {
            auto database = connect (file);
            const auto version = schemaVersion (database);
            if (version > newestSchemaVersion()) return Error { "The library was saved by a newer version of AIDJ. Update the program to open it." };
            if (version > 0 && version < newestSchemaVersion()) Backups::makeNow (file, "version " + std::to_string (version));
        }

        return std::shared_ptr<Library> (new Library (std::make_unique<Impl> (file)));
    }
    catch (const SQLite::Exception& e)
    {
        const auto isDamaged = e.getErrorCode() == SQLITE_CORRUPT || e.getErrorCode() == SQLITE_NOTADB;
        if (isDamaged) return Error { "The library " + quoteText (file) + " is damaged." + lookAtBackups };
        return Error { "The library " + quoteText (file) + " can't be opened: " + e.what() };
    }
    catch (const std::exception& e)
    {
        return Error { "The library " + quoteText (file) + " can't be opened: " + e.what() };
    }
}

// Changes -------------------------------------------------------------------------------------------

Status Library::Impl::commit (Batch batch, Change* undo)
{
    if (batch.isEmpty()) return Ok();

    // What is in memory has to be what will be read tomorrow, so an analysis goes through its saved form.
    for (auto& entry : batch.tracks)
    {
        const auto* old = catalog.find (entry.track->id);
        const auto& analysis = entry.track->analysis;
        if (analysis == nullptr || (old != nullptr && old->track->analysis == analysis)) continue;
        auto track = std::make_shared<Track> (*entry.track);
        track->analysis = unpackAnalysis (pack (*analysis));
        entry = Entry (std::move (track), entry.cuesAreAligned);
    }

    try                                         { store.save (batch, catalog); }
    catch (const SQLite::Exception& e)          { return saveError (e); }

    if (undo != nullptr)
    {
        const auto noteTrack = [&] (TrackId id, TrackRef after)
        {
            const auto* old = catalog.find (id);
            auto& step = undo->tracks.try_emplace (id, Change::Step<TrackRef> { old != nullptr ? old->track : nullptr, nullptr }).first->second;
            step.after = std::move (after);
        };
        const auto noteCrate = [&] (CrateId id, std::optional<CrateEntry> after)
        {
            const auto old = catalog.crates.find (id);
            auto& step = undo->crates.try_emplace (id, Change::Step<std::optional<CrateEntry>> {}).first->second;
            if (! step.before && ! step.after && old != catalog.crates.end()) step.before = old->second;
            step.after = std::move (after);
        };

        for (const auto id : batch.removedTracks)   noteTrack (id, nullptr);
        for (auto& entry : batch.tracks)            noteTrack (entry.track->id, entry.track);
        for (const auto id : batch.removedCrates)   noteCrate (id, {});
        for (auto& entry : batch.crates)            noteCrate (entry.crate.id, entry);
    }

    const std::unique_lock lock (reading);
    for (const auto id : batch.removedTracks)       catalog.remove (id);
    for (auto& entry : batch.tracks)                catalog.put (std::move (entry));
    for (const auto id : batch.removedCrates)       catalog.crates.erase (id);
    for (auto& entry : batch.crates)                { const auto id = entry.crate.id; catalog.crates[id] = std::move (entry); }
    return Ok();
}

void Library::Impl::remember (Change change)
{
    if (change.tracks.empty() && change.crates.empty()) return;
    undoable.push_back (std::move (change));
    if (undoable.size() > mostUndoable) undoable.pop_front();
}

Status Library::Impl::editTrack (TrackId id, const std::string& what, const std::function<Result<bool> (Track&, Entry&)>& edit)
{
    {
        const std::scoped_lock lock (writing);
        const auto* old = catalog.find (id);
        if (old == nullptr) return Error { "There is no track t" + std::to_string (id) + " in the library." };

        auto track = std::make_shared<Track> (*old->track);
        Entry flags;
        flags.cuesAreAligned = old->cuesAreAligned;
        const auto edited = edit (*track, flags);
        if (! edited)   return edited.error();
        if (! *edited)  return Ok();

        Change change { what, {}, {} };
        Batch batch;
        batch.tracks.push_back (Entry (std::move (track), flags.cuesAreAligned));
        if (auto done = commit (std::move (batch), what.empty() ? nullptr : &change); ! done) return done;
        remember (std::move (change));
    }

    notify ({ id });
    return Ok();
}

std::optional<std::string> Library::undo()
{
    std::vector<TrackId> changed;
    std::string what;

    {
        const std::scoped_lock lock (impl->writing);
        if (impl->undoable.empty()) return {};
        const auto& change = impl->undoable.back();
        Batch batch;

        for (auto& [id, step] : change.tracks)
        {
            const auto* now = impl->catalog.find (id);
            changed.push_back (id);
            if (step.before == nullptr)                     { if (now != nullptr) batch.removedTracks.push_back (id); }
            else if (now == nullptr || step.after == nullptr) batch.tracks.push_back (Entry (step.before, true));
            else                                            batch.tracks.push_back (Entry (withoutStep (*now->track, *step.before, *step.after), now->cuesAreAligned));
        }

        for (auto& [id, step] : change.crates)
        {
            if (step.before)                                batch.crates.push_back (*step.before);
            else if (impl->catalog.crates.contains (id))    batch.removedCrates.push_back (id);
        }

        what = change.what;
        if (! impl->commit (std::move (batch), nullptr)) return {};
        impl->undoable.pop_back();
    }

    impl->notify (changed);
    return what;
}

// Reading -------------------------------------------------------------------------------------------

TrackRef Library::find (TrackId id) const
{
    const std::shared_lock lock (impl->reading);
    const auto* entry = impl->catalog.find (id);
    return entry != nullptr ? entry->track : nullptr;
}

TrackRef Library::findPath (const std::string& path) const
{
    const std::shared_lock lock (impl->reading);
    const auto* entry = impl->catalog.findPath (path);
    return entry != nullptr ? entry->track : nullptr;
}

int Library::size() const
{
    const std::shared_lock lock (impl->reading);
    return (int) impl->catalog.entries().size();
}

std::vector<Played> Library::history (int limit) const
{
    const std::scoped_lock lock (impl->writing);
    try                                         { return impl->store.history (limit); }
    catch (const SQLite::Exception&)            { return {}; }
}

// Listeners -----------------------------------------------------------------------------------------

void Library::Impl::notify (const std::vector<TrackId>& ids)
{
    // Called without the lock, so that a listener can remove itself. Many changes go out as "a lot".
    std::map<int, Listener> now;
    {
        const std::scoped_lock lock (listenerLock);
        now = listeners;
    }
    for (auto& [number, listener] : now) listener (ids.size() <= 1000 ? ids : std::vector<TrackId>());
}

int Library::addListener (Listener listener)
{
    const std::scoped_lock lock (impl->listenerLock);
    impl->listeners[impl->nextListener] = std::move (listener);
    return impl->nextListener++;
}

void Library::removeListener (int number)
{
    const std::scoped_lock lock (impl->listenerLock);
    impl->listeners.erase (number);
}

void Library::setTagReader (TagReader reader)
{
    const std::scoped_lock lock (impl->writing);
    impl->readTags = std::move (reader);
}
}
