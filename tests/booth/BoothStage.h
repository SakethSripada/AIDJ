#pragma once

#include "EngineTests.h"
#include "booth/Booth.h"
#include <map>
#include <memory>

namespace spritz::booth::test
{
using engine::test::rate;

inline constexpr Frame blockFrames = 512;

/** What a track for the tests is like. Clicks fall on its beats. */
struct TrackSpec
{
    TrackId id = 1;
    double bpm = 120, firstBeat = 0, seconds = 120;
    std::vector<Cue> cues {};
    bool hasGrid = true, isAnalyzed = true;
    AssetRef sound {};                                  // else clicks
};

TrackRef trackOf (const TrackSpec&);
AssetRef soundOf (const TrackSpec&);

/** A booth with an engine that is rendered in blocks of a device. Presses fall between two blocks. */
class BoothStage : public TrackSource
{
public:
    explicit BoothStage (double latencySeconds = 0);

    /** Makes the track known and puts it on a deck. */
    TrackRef load (int deck, const TrackSpec&);
    TrackRef add (const TrackSpec&);

    void run (double seconds)                           { runFrames ((Frame) std::llround (seconds * rate)); }
    void runFrames (Frame);                             // rounded to whole blocks
    void runUntil (int deck, double seconds);           // the deck gets there
    /** The clock of the program, for how long a button is held while no audio runs. */
    void wait (double seconds)                          { extraNs += (std::uint64_t) (seconds * 1.0e9); }

    void tap (int deck, Button b, int argument = 0, Hand hand = Hand::person)
    {
        booth.press (deck, b, argument, hand);
        booth.release (deck, b, argument, hand);
    }

    engine::DeckState deck (int) const;
    /** To the fraction of a frame, at the end of what has been rendered. */
    double seconds (int d) const                        { return deck (d).sourceSeconds; }
    double beat (int d) const                           { return deck (d).beat; }
    Frame now() const                                   { return engine.position(); }

    const std::vector<float>& sound (int deck) const    { return sounds[(std::size_t) deck]; }
    /** The loudest sample of a deck since a frame. */
    float peakSince (int deck, Frame) const;

    TrackRef find (TrackId id) const override           { return tracks.count (id) != 0 ? tracks.at (id) : nullptr; }

    /** Loads wait here if they are held back. */
    struct Waiting { TrackRef track; std::function<void (Result<AssetRef>)> done; };
    std::vector<Waiting> waiting;
    bool holdsLoads = false;

    std::map<TrackId, TrackRef> tracks;
    std::map<TrackId, AssetRef> assets;
    std::vector<Track> edits;
    std::vector<int> taken;

    engine::Engine engine;
    Booth booth;

private:
    std::uint64_t clockNs() const                       { return 1'000'000'000 + extraNs + (std::uint64_t) ((double) engine.position() / rate * 1.0e9); }

    std::uint64_t extraNs = 0;
    std::array<std::vector<float>, engine::maxDecks> sounds;
};

/** Where the clicks of two decks are from each other, in frames: the farthest that one of the first is from its
    closest in the second, from a frame on. */
double worstDistance (const BoothStage&, int deckA, int deckB, Frame from);
}
