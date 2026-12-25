#pragma once

#include "engine/Parameters.h"
#include "music/TempoMap.h"
#include <array>
#include <cstdint>

namespace spritz::engine
{
struct DeckState
{
    std::uint64_t segment = 0, track = 0;       // 0: nothing
    double sourceSeconds = 0;                   // of the track, at the end of the last quantum
    double beat = 0;                            // of the track; 0 without a grid
    double rate = 0;                            // of the source against real time: 0 stopped, negative backward
    double loopStart = 0, loopBeats = 0;        // in beats of the track; loopBeats 0: no loop is on
    double slipBeat = 0;                        // where it would be, with slip on
    double phaseOffset = 0;                     // beats that it was nudged away from the set

    bool isLoaded = false, isPlaying = false, isTaken = false, isScratching = false, isStarved = false;
    bool followsTempo = false, locksPhase = false, keyLock = true, slip = false, isCued = false;

    std::array<float, 2> peak {};               // after the fader, of the last block
    std::array<float, 2> peakBeforeFader {};
    std::array<float, numStems> stemLevel {};   // RMS, before the fader
};

/** One consistent picture of the engine, published after every device block. */
struct Snapshot
{
    Frame frame = 0;                            // that will be rendered next
    std::uint64_t hostTimeNs = 0;               // when the device asked for the block that ends there
    std::uint64_t planRevision = 0;
    std::uint32_t lastCommand = 0;              // the last one that was applied and has a sequence other than 0
    double beat = 0, bpm = 120;
    bool isPaused = false, tempoIsTaken = false;
    Frame plannedUntil = 0;

    std::array<DeckState, maxDecks> decks {};

    /** What every parameter is right now, and whether a hand holds it. */
    std::array<std::array<float, numDeckParams>, maxDecks> deckValues {};
    std::array<float, numMasterParams> masterValues {};
    std::array<std::array<std::uint64_t, (numDeckParams + 63) / 64>, maxDecks> deckHeld {};
    std::uint32_t masterHeld = 0;

    std::uint32_t samplesPlaying = 0;           // a bit for each slot
    std::array<float, 2> masterPeak {}, cuePeak {};
    float limiterReduction = 0;                 // dB, 0 or more
    float shortTermLoudness = -70;              // LUFS over 3 s
    float load = 0;                             // of the time that a block has, 1 is all

    bool isHeld (ParamId p) const
    {
        if (p.isMaster()) return (masterHeld >> p.index) & 1u;
        return (deckHeld[p.scope][p.index / 64] >> (p.index % 64)) & 1u;
    }

    float value (ParamId p) const               { return p.isMaster() ? masterValues[p.index] : deckValues[p.scope][p.index]; }
};

/** Something that happened, exactly once each. */
struct Event
{
    enum class Kind : std::uint8_t
    {
        planAdopted,                            // a: revision
        planTooLate,                            // a: revision; the old plan goes on
        commandApplied,                         // a: sequence
        segmentStarted, segmentEnded,           // a: segment, b: deck
        deckEnded,                              // a: deck; a taken deck reached the end of its track
        starved,                                // a: deck; its sound wasn't in memory
        blockLate,                              // a: microseconds over
        planEnded,                              // the music after it is a loop
        badSamples                              // a: deck; not-a-number was silenced
    };

    Kind kind {};
    Frame at = 0;
    std::uint64_t a = 0, b = 0;
};
}
