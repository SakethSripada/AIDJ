#include "HeardSnapshots.h"
#include <algorithm>
#include <cmath>

namespace spritz::ui
{
void HeardSnapshots::add (const engine::Snapshot& s, double latency, double sampleRate)
{
    if (count == 0) first = s;                      // where the controls stand before anything is heard
    if (s.hostTimeNs == 0) return;
    if (count > 0 && s.hostTimeNs == last (0).snapshot.hostTimeNs && s.frame == last (0).snapshot.frame) return;
    if (count > 0 && s.frame < last (0).snapshot.frame) count = 0;

    // Some drivers give times that shake by a millisecond. The frames don't, so they say how time goes on, and the
    // times only correct it slowly. What differs by more is another device or a pause.
    const double given = (double) s.hostTimeNs * 1.0e-9 + latency - (double) s.frame / sampleRate;
    const double difference = given - origin;
    origin = count == 0 || std::abs (difference) > 0.02 ? given : origin + 0.05 * difference;

    ring[count % capacity] = { s, origin + (double) s.frame / sampleRate };
    ++count;
}

engine::Snapshot HeardSnapshots::at (double seconds, const Tracks& tracks) const
{
    if (count == 0) return first;

    const std::size_t kept = std::min (count, capacity);
    std::size_t back = 0;
    while (back + 1 < kept && last (back).at > seconds) ++back;

    auto s = last (back).snapshot;
    if (s.isPaused) return s;
    const double by = std::clamp (seconds - last (back).at, -longestGuess, longestGuess);
    s.beat += by * s.bpm / 60.0;

    for (auto& d : s.decks)
    {
        if (! d.isLoaded || ! d.isPlaying || d.rate == 0.0) continue;
        const auto track = tracks ? tracks ((TrackId) d.track) : nullptr;
        const auto* grid = track == nullptr ? nullptr : track->analysis != nullptr ? &track->analysis->grid : &track->fileGrid;
        const double before = d.sourceSeconds;
        d.sourceSeconds += by * d.rate;

        // By how much the beat has moved, not where it is: the deck may play with a grid from before a correction.
        double beats = by * d.rate * 2.0;
        if (grid != nullptr && grid->isValid()) beats = grid->beatAt (d.sourceSeconds) - grid->beatAt (before);
        d.slipBeat += beats;
        d.beat += beats;

        const double end = d.loopStart + d.loopBeats;
        if (d.loopBeats > 0.0 && d.rate > 0.0 && d.beat >= end && d.beat - beats < end)
        {
            const double loopSeconds = grid != nullptr && grid->isValid() ? grid->secondsAt (end) - grid->secondsAt (d.loopStart) : d.loopBeats * 0.5;
            d.beat -= d.loopBeats;
            d.sourceSeconds -= loopSeconds;
        }
    }
    return s;
}
}
