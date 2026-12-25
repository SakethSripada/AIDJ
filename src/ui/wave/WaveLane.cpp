#include "WaveLane.h"
#include "ui/support/Format.h"
#include <algorithm>
#include <cmath>

namespace spritz::ui
{
using engine::DeckParam;

namespace
{
constexpr double shortest = 1.0e-6;             // beats

/** The way of a place through its track. A grid that isn't steady is followed in pieces of a bar. */
std::vector<WaveStretch> along (const plan::Timeline::Place& place, const BeatGrid& grid, double from, double to, double now)
{
    std::vector<WaveStretch> stretches;

    for (std::size_t i = 1; i < place.path.size(); ++i)
    {
        const auto &a = place.path[i - 1], &b = place.path[i];
        const double start = std::max ({ a.setBeat, from, place.startBeat }), end = std::min ({ b.setBeat, to, place.endBeat });
        if (b.setBeat - a.setBeat < shortest || end - start < shortest) continue;

        const auto trackBeat = [&] (double setBeat) { return a.trackBeat + (setBeat - a.setBeat) * (b.trackBeat - a.trackBeat) / (b.setBeat - a.setBeat); };
        const double step = grid.isSteady() ? end - start : 4.0;

        for (double at = start; at < end - shortest;)
        {
            const double next = std::min (end, (std::floor (at / step + shortest) + 1.0) * step);
            const double until = grid.isSteady() ? end : next;
            stretches.push_back ({ at, until, grid.secondsAt (trackBeat (at)), grid.secondsAt (trackBeat (until)), place.id, place.startBeat > now });
            at = until;
        }
    }

    return stretches;
}

/** A deck that a hand plays: on from where it is, at the speed that it has. One that stands still is
    shown at the speed that it would have. */
WaveStretch byHand (const engine::Snapshot& now, const engine::DeckState& deck, const Track& track, double from, double to)
{
    const auto* analysis = track.analysis.get();
    const double own = analysis != nullptr && analysis->grid.isValid() ? analysis->grid.bpmAt (deck.beat) : now.bpm;
    const double rate = std::abs (deck.rate) > 0.05 && ! deck.isScratching ? std::abs (deck.rate) : deck.followsTempo ? now.bpm / own : 1.0;
    const double secondsPerBeat = 60.0 / std::max (20.0, now.bpm) * rate;

    WaveStretch s { from, to, deck.sourceSeconds + (from - now.beat) * secondsPerBeat, deck.sourceSeconds + (to - now.beat) * secondsPerBeat };
    const double length = analysis != nullptr ? analysis->seconds : track.seconds;
    if (s.startSeconds < 0.0)       s = { s.beatAt (0.0), s.endBeat, 0.0, s.endSeconds };
    if (s.endSeconds > length)      s = { s.startBeat, s.beatAt (length), s.startSeconds, length };
    return s;
}
}

SoundGains gainsOf (const engine::Snapshot& s, int deck)
{
    const auto value = [&] (DeckParam p) { return s.value (engine::deckParam (deck, p)); };
    SoundGains g { value (DeckParam::low), value (DeckParam::mid), value (DeckParam::high) };
    for (int i = 0; i < numStems; ++i) g.stems[(std::size_t) i] = s.value (engine::stemGain (deck, (Stem) i));
    return g;
}

WaveLane WaveLane::of (Source& source, const PlannedMoves& moves, int deck, double fromBeat, double toBeat, double shift)
{
    const auto& now = source.snapshot();
    const auto& state = now.decks[(std::size_t) deck];
    const auto& status = source.deck (deck);
    WaveLane lane;
    lane.deck = deck;
    lane.gains = gainsOf (now, deck);
    lane.isTaken = state.isTaken;
    lane.isSounding = state.isPlaying;

    if (state.isTaken && status.track != nullptr)
    {
        auto stretch = byHand (now, state, *status.track, fromBeat - shift, toBeat - shift);
        stretch.startBeat += shift;
        stretch.endBeat += shift;
        lane.parts.push_back ({ status.track, {} });
        if (stretch.endBeat - stretch.startBeat > shortest) lane.parts.back().stretches.push_back (stretch);
        lane.state = state.loopBeats > 0.0 && state.isPlaying ? "Looping" : state.isPlaying ? "Held" : "Stopped";
        return lane;
    }

    const auto* session = moves.state();
    double next = -1.0;
    bool isNext = false;                        // it starts as soon as the set goes on

    if (session != nullptr && session->timeline != nullptr)
        for (auto& place : session->timeline->places)
        {
            if (place.deck != deck || place.endBeat <= now.beat - 64.0) continue;
            isNext = isNext || std::abs (place.startBeat - now.beat) < 0.5;
            if (place.startBeat > now.beat && next < 0.0) next = place.startBeat - now.beat;
            if (place.endBeat <= fromBeat || place.startBeat >= toBeat) continue;
            const auto track = source.track (place.track);
            if (track == nullptr) continue;
            lane.parts.push_back ({ track, along (place, track->analysis != nullptr ? track->analysis->grid : BeatGrid(), fromBeat, toBeat, now.beat) });
        }

    if (state.isPlaying)            lane.state = "Playing";
    else if (status.isLoading)      lane.state = "Loading";
    else if (isNext)                lane.state = "Next";
    else if (next >= 0.0)
    {
        const auto distance = distanceText (next);
        lane.state = distance.substring (0, 1).toUpperCase() + distance.substring (1);
    }
    else if (state.isLoaded)        lane.state = "Loaded";
    else                            lane.state = "Empty";
    return lane;
}
}
