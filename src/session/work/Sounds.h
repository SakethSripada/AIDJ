#pragma once

#include "base/Result.h"
#include "media/PcmAsset.h"
#include "music/Track.h"
#include "session/work/Workers.h"
#include <functional>
#include <map>
#include <optional>
#include <string>

namespace spritz::session
{
/** The sound of tracks in memory: loads what is needed soon, and lets go of what isn't when there is too much
    of it. Any thread but the audio thread. */
class Sounds
{
public:
    using Load = std::function<Result<AssetRef> (const Track&)>;
    using Done = std::function<void (Result<AssetRef>)>;

    struct Setup
    {
        const TrackSource& tracks;
        Load load;                              // takes seconds
        double sampleRate = 44100;
        std::int64_t budget = 0;                // bytes
        std::function<void (TrackId)> changed;  // a sound is there, or can't be had. From any thread
    };

    Sounds (Setup, Workers&);

    /** The sound if it is in memory. */
    AssetRef find (TrackId) const;
    /** Waits until it is loaded. */
    Result<AssetRef> load (TrackId);
    /** Calls back from any thread, also at once. */
    void load (TrackId, Done);

    /** What will be heard, in the order in which it is needed. The first two are loaded in any case, the others as
        far as the budget allows. `alsoUsed` isn't loaded, but stays if it is there. */
    void want (const std::vector<TrackId>& inOrder, const std::vector<TrackId>& alsoUsed);

    /** Loads it afresh, such as when its stems are ready. The old one stays until then. Nothing if it isn't there. */
    void renew (TrackId);

    /** Why it couldn't be loaded. A later attempt may work, so this is forgotten with the next load(). */
    std::optional<std::string> problem (TrackId) const;

    /** How long loading one is going to take, judging by those before. */
    double expectedSeconds() const;
    std::int64_t bytes() const;

private:
    struct Entry
    {
        AssetRef asset;
        std::int64_t bytes = 0;
        bool isLoading = false, mustRenew = false;
        std::string problem;
        std::uint64_t usedAt = 0;
        std::vector<Done> waiting;
    };

    const Setup setup;
    Workers& workers;
    mutable std::mutex mutex;
    mutable std::map<TrackId, Entry> entries;
    mutable std::uint64_t uses = 0;
    std::vector<TrackId> needed;
    double usualSeconds = 6;

    void begin (TrackId, Entry&);
    void run (TrackId);
    void trim();
    std::int64_t expectedBytes (TrackId) const;
};
}
