#pragma once

#include "engine/Telemetry.h"
#include "library/Library.h"
#include <array>
#include <vector>

namespace spritz::session
{
/** Notices which tracks the audience hears, on any deck and by whatever hand. A track counts as played after
    half a minute, or half of it if it is shorter. */
class PlayedTracks
{
public:
    explicit PlayedTracks (double rate) : sampleRate (rate) {}

    /** Call it some times a second. Returns what has just ended, with how long it was heard. */
    std::vector<library::Played> look (const engine::Snapshot&, const TrackSource&, std::int64_t unixSeconds, const std::string& set);
    /** Ends what is still going on. */
    std::vector<library::Played> finish (const TrackSource&, const std::string& set);

private:
    struct Heard { std::uint64_t track = 0; double seconds = 0; std::int64_t since = 0; };

    const double sampleRate;
    std::array<Heard, engine::maxDecks> decks {};
    Frame lastFrame = 0;

    static void conclude (Heard&, const TrackSource&, const std::string& set, std::vector<library::Played>&);
};
}
