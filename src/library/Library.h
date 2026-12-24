#pragma once

#include "base/Result.h"
#include "music/Track.h"
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

/** The user's music: tracks, crates and what has been played, in one SQLite file. The user's audio files are
    only ever read. Every method may be called from any thread; none may be called from the audio thread. */
namespace aidj::library
{
using CrateId = std::int64_t;

struct Crate
{
    enum class Kind : std::uint8_t { folder, crate, smart };

    CrateId id = 0, parent = 0;                 // parent 0: at the top
    Kind kind = Kind::crate;
    std::string name;
    std::string rule;                           // of a smart crate, in the language of search()
    int position = 0, trackCount = 0;
};

enum class SortBy : std::uint8_t { fit, title, artist, bpm, key, energy, duration, added, plays, rating, position, lastPlayed };

struct Query
{
    /** Words, "quoted words", and filters: bpm=122..128 key~8A key=8A energy>=6 genre=house artist=x year=2015..
        rating>=3 played=no stems=yes vocals=no added<30d tag=x crate='Peak time'. A minus in front excludes. */
    std::string text;
    std::optional<CrateId> crate;
    std::optional<TrackId> after;               // for SortBy::fit: what it should follow
    SortBy sort = SortBy::title;
    bool descending = false;
    int limit = 0, offset = 0;                  // limit 0: all
};

struct Match { TrackRef track; float fit = 0; std::string reason; };        // fit: 0 to 100, with `after`
struct Matches { std::vector<Match> items; int total = 0; };

struct Played
{
    TrackId track = 0;
    std::int64_t at = 0;                        // Unix seconds
    double secondsHeard = 0;
    std::string set;                            // the name of the set, usually its date
};

struct ImportReport { int added = 0, updated = 0, missing = 0, crates = 0; std::vector<std::string> problems; };

class Library final : public TrackSource
{
public:
    /** Opens or makes the file. Keeps a backup from each of the last days it was changed. */
    static Result<std::shared_ptr<Library>> open (const std::string& file);
    ~Library() override;

    TrackRef find (TrackId) const override;
    TrackRef findPath (const std::string& path) const;
    Matches search (const Query&) const;
    int size() const;

    /** Reads the tags of files, and adds those that are new. Folders are searched for audio files. */
    ImportReport add (const std::vector<std::string>& paths, const std::function<bool (double)>& keepGoing = {});
    Status update (const Track&);               // titles, rating, tags, cues, lock: whatever a person can edit
    Status setAnalysis (TrackId, std::shared_ptr<const TrackAnalysis>);
    Status setHasStems (TrackId, bool);
    Status remove (TrackId);                    // from the library, never from the disk
    Status relocate (TrackId, const std::string& newPath);
    int relocateFolder (const std::string& oldPrefix, const std::string& newPrefix);

    std::vector<Crate> crates() const;
    std::vector<TrackRef> tracksIn (CrateId) const;
    Result<CrateId> createCrate (Crate);
    Status updateCrate (const Crate&);
    Status removeCrate (CrateId);
    Status addToCrate (CrateId, const std::vector<TrackId>&, int position = -1);
    Status removeFromCrate (CrateId, const std::vector<int>& positions);
    Status moveInCrate (CrateId, const std::vector<int>& positions, int to);

    void notePlayed (const Played&);
    std::vector<Played> history (int limit = 1000) const;

    /** Undoes the last change that a person made to tracks or crates. */
    std::optional<std::string> undo();

    /** Called on the thread that made the change, after it. Ids are empty if a lot has changed. */
    using Listener = std::function<void (const std::vector<TrackId>&)>;
    int addListener (Listener);
    void removeListener (int);

private:
    struct Impl;
    explicit Library (std::unique_ptr<Impl>);
    std::unique_ptr<Impl> impl;
};

/** How well `next` follows `current`, 0 to 100, and why. Used by search, suggestions and the autopilot. */
struct Fit { float score = 0; std::string reason; };
Fit fitBetween (const Track& current, const Track& next);

/** Other programs' libraries. They are only read. */
ImportReport importRekordboxXml (Library&, const std::string& file, const std::function<bool (double)>& keepGoing = {});
ImportReport importSerato (Library&, const std::string& seratoFolder, const std::function<bool (double)>& keepGoing = {});
ImportReport importPlaylist (Library&, const std::string& m3uFile);
Status exportPlaylist (const Library&, CrateId, const std::string& m3uFile);
}
