#pragma once

#include "music/TrackAnalysis.h"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace spritz
{
/** Permanent and never reused. People and agents see it as t812. */
using TrackId = std::int64_t;

struct Cue
{
    static constexpr int mainCue = -1;

    int slot = mainCue;                         // 0 is hot cue A
    double seconds = 0;
    double loopSeconds = 0;                     // more than 0: a saved loop of this length
    std::string name;
    std::uint32_t color = 0;                    // 0xRRGGBB, 0 for the usual one of the slot

    bool operator== (const Cue&) const = default;
};

struct Track
{
    TrackId id = 0;
    std::string path;                           // UTF-8, absolute
    std::string title, artist, album, genre, comment, label;
    int year = 0, rating = 0;                   // rating: 0 to 5 stars
    std::uint32_t color = 0;
    std::vector<std::string> tags;

    double seconds = 0;
    double fileBpm = 0;                         // from the file's tags, a hint until it is analyzed
    std::string fileKey;
    BeatGrid fileGrid;                          // from another DJ program, a hint like the two above

    std::shared_ptr<const TrackAnalysis> analysis;      // null until it has been analyzed
    std::vector<Cue> cues;
    bool hasStems = false, isMissing = false, gridIsLocked = false;

    std::int64_t addedAt = 0, lastPlayedAt = 0;         // Unix seconds
    int playCount = 0;
};

using TrackRef = std::shared_ptr<const Track>;

/** Where plans, the critic and the engine's loader get tracks from. Any thread. */
class TrackSource
{
public:
    virtual ~TrackSource() = default;
    virtual TrackRef find (TrackId) const = 0;  // null if there is none
};
}
