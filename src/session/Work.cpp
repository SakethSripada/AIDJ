#include "SessionImpl.h"
#include "session/set/SetFile.h"
#include <algorithm>
#include <filesystem>

/** What the jobs do. */
namespace spritz::session
{
namespace
{
namespace fs = std::filesystem;
using KeepGoing = std::function<bool (double)>;

fs::path pathOf (const std::string& utf8)                   { return std::u8string (utf8.begin(), utf8.end()); }

std::string extensionOf (const std::string& path)
{
    auto text = pathOf (path).extension().u8string();
    std::string result (text.begin(), text.end());
    std::transform (result.begin(), result.end(), result.begin(), [] (char c) { return c >= 'A' && c <= 'Z' ? (char) (c + 32) : c; });
    return result;
}

std::string nameOf (const std::string& path)
{
    const auto p = pathOf (path);
    const auto text = (p.has_filename() ? p.filename() : p.parent_path().filename()).u8string();
    return { text.begin(), text.end() };
}

KeepGoing partOf (const KeepGoing& all, double from, double length)
{
    return [all, from, length] (double x) { return ! all || all (from + x * length); };
}
}

/** Agents get at the folders that a person has opened, and at nothing else on the disk. */
Status Session::Impl::mayTouch (const std::string& path, const Actor& by) const
{
    if (by.isPerson) return Ok {};
    std::error_code problem;
    const auto wanted = fs::weakly_canonical (pathOf (path), problem);
    if (problem) return Error { "that isn't a path" };

    for (auto& folder : now.openFolders)
    {
        const auto open = fs::weakly_canonical (pathOf (folder), problem);
        if (problem || open.empty()) continue;
        // Links and ".." are resolved by now, so this compares real folders name by name.
        const auto end = std::mismatch (open.begin(), open.end(), wanted.begin(), wanted.end()).first;
        if (end == open.end()) return Ok {};
    }
    return Error { "agents may only use folders that a person has opened for them" };
}

//==============================================================================
Result<AssetRef> Session::Impl::loadTrack (const Track& track) const
{
    if (options.loadSound) return options.loadSound (track);

    const auto sound = analysis::decode (track.path, [this] (double) { return ! isClosing; });
    if (! sound) return sound.error();
    if (track.hasStems)
        if (const auto stems = cache.loadStems (analysis::Cache::keyOf (track.path)); stems) return analysis::makeAsset (*sound, engine.config().sampleRate, &*stems);
    return analysis::makeAsset (*sound, engine.config().sampleRate);
}

Status Session::Impl::analyzeTrack (const Track& track, const KeepGoing& keepGoing)
{
    const auto sound = analysis::decode (track.path, partOf (keepGoing, 0, 0.1));
    if (! sound) return sound.error();
    const auto key = analysis::Cache::keyOf (track.path);
    const auto stems = cache.hasStems (key) ? cache.loadStems (key) : std::nullopt;

    // The picture comes first, since that is what people look for.
    if (const auto saved = cache.saveWaveform (key, analysis::makeWaveform (*sound, stems ? &*stems : nullptr)); ! saved) return saved;
    if (const auto tags = analysis::readTags (track.path); tags && ! tags->picture.empty()) (void) cache.saveArtwork (key, tags->picture);

    auto found = analysis::analyze (*sound, models, stems ? &*stems : nullptr, partOf (keepGoing, 0.15, 0.85));
    if (! found) return found.error();
    if (stems && ! track.hasStems) if (const auto noted = library->setHasStems (track.id, true); ! noted) return noted;
    return library->setAnalysis (track.id, std::make_shared<const TrackAnalysis> (std::move (*found)));
}

Status Session::Impl::separateTrack (const Track& track, const KeepGoing& keepGoing)
{
    const auto sound = analysis::decode (track.path, partOf (keepGoing, 0, 0.05));
    if (! sound) return sound.error();
    const auto key = analysis::Cache::keyOf (track.path);

    if (! cache.hasStems (key))
    {
        const auto stems = analysis::separate (*sound, models, partOf (keepGoing, 0.05, 0.75));
        if (! stems) return stems.error();
        if (const auto saved = cache.saveStems (key, *stems); ! saved) return saved;
    }

    if (const auto noted = library->setHasStems (track.id, true); ! noted) return noted;
    const auto analyzed = analyzeTrack (track, partOf (keepGoing, 0.8, 0.2));
    sounds.renew (track.id);
    return analyzed;
}

//==============================================================================
int Session::Impl::import (std::vector<std::string> paths, const Actor& by)
{
    const Change change (*this);
    const auto what = "import " + (paths.size() == 1 ? nameOf (paths.front()) : std::to_string (paths.size()) + " things");
    if (const auto allowed = mustBe (by, Permission::perform, "import music"); ! allowed) return failedJob (what, allowed.error().message);
    for (auto& p : paths) if (const auto allowed = mayTouch (p, by); ! allowed) return failedJob (what, allowed.error().message);

    return startJob (what, [this, paths = std::move (paths), by] (JobControl& control) -> Status
    {
        std::vector<std::string> files;
        library::ImportReport all;
        const auto keepGoing = [&] (double part) { control.progress = (float) part; giveWay (control); return ! control.isCanceled && ! isClosing; };
        const auto add = [&] (const library::ImportReport& r)
        {
            all.added += r.added;
            all.updated += r.updated;
            all.problems.insert (all.problems.end(), r.problems.begin(), r.problems.end());
        };

        for (auto& p : paths)
        {
            const auto extension = extensionOf (p);
            if (extension == ".xml") add (library::importRekordboxXml (*library, p, keepGoing));
            else if (extension == ".m3u" || extension == ".m3u8") add (library::importPlaylist (*library, p));
            else if (nameOf (p) == "_Serato_") add (library::importSerato (*library, p, keepGoing));
            else files.push_back (p);
        }
        if (! files.empty()) add (library->add (files, keepGoing));
        if (control.isCanceled) return Error { "canceled" };

        // What is new can't be planned with until it has been listened to.
        std::vector<TrackId> fresh;
        for (auto& match : library->search ({}).items)
            if (match.track->analysis == nullptr && ! match.track->isMissing) fresh.push_back (match.track->id);

        later ([this, fresh, all]
        {
            log (Kind::job, "", std::to_string (all.added) + " new tracks" + (all.updated > 0 ? ", " + std::to_string (all.updated) + " updated" : ""));
            if (! fresh.empty())
                startJob ("analyze " + std::to_string (fresh.size()) + " tracks", fresh, [this] (const Track& t, const KeepGoing& k) { return analyzeTrack (t, k); });
        });

        if (all.added + all.updated == 0 && ! all.problems.empty()) return Error { all.problems.front() };
        return Ok {};
    });
}

int Session::Impl::exportSet (std::string file, const Actor& by)
{
    const Change change (*this);
    const auto what = "export " + nameOf (file);
    if (const auto allowed = mustBe (by, Permission::perform, "export"); ! allowed) return failedJob (what, allowed.error().message);
    if (const auto allowed = mayTouch (file, by); ! allowed) return failedJob (what, allowed.error().message);
    if (now.plan->items.empty()) return failedJob (what, "the plan is empty");

    return startJob (what, [this, plan = now.plan, file] (JobControl& control)
    {
        // Straight from the files, so that a long set doesn't push out what the live one needs.
        const auto load = [this] (TrackId id) -> AssetRef
        {
            if (auto there = sounds.find (id)) return there;
            const auto track = library->find (id);
            const auto loaded = track != nullptr ? loadTrack (*track) : Result<AssetRef> (nullptr);
            return loaded ? *loaded : nullptr;
        };
        const critic::Sources from { *library, load, [this] (std::string_view name) { return samples.find (name); } };
        return renderToFile (*plan, from, options.engine, file, [&] (double part)
        {
            control.progress = (float) part;
            giveWay (control);
            return ! control.isCanceled && ! isClosing;
        });
    });
}
}
