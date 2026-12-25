#pragma once

#include "engine/Telemetry.h"
#include "music/Track.h"
#include <array>
#include <functional>

namespace spritz::ui
{
/** The engine as it is heard now. What it reports lies ahead of that by the latency of the sound card, and comes in
    steps as long as a device block, which would make waveforms shake. So the reports are kept for a while, and the
    one that is heard is carried on to the moment that is asked for. */
class HeardSnapshots
{
public:
    /** `latency`: seconds from Snapshot::hostTimeNs until its frame is heard. */
    void add (const engine::Snapshot&, double latency, double sampleRate);

    using Tracks = std::function<TrackRef (TrackId)>;
    /** `seconds` is on the clock of the host time. */
    engine::Snapshot at (double seconds, const Tracks&) const;

    void clear()                                { count = 0; }

private:
    static constexpr std::size_t capacity = 32;
    static constexpr double longestGuess = 0.25;        // seconds without news, after which everything stands still

    struct Heard { engine::Snapshot snapshot; double at = 0; };
    std::array<Heard, capacity> ring;
    std::size_t count = 0;                      // of all that were added
    engine::Snapshot first;
    double origin = 0;                          // when frame 0 would have been heard

    const Heard& last (std::size_t back) const  { return ring[(count - 1 - back) % capacity]; }
};
}
