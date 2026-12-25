#pragma once

#include "booth/EngineLink.h"

namespace spritz::booth
{
/** What a deck of the engine does, with everything that it has been told but may not have got to yet. */
struct DeckNow
{
    std::uint64_t track = 0;
    bool isLoaded = false, isTaken = false;
    bool isPlaying = false, isBraking = false, isScratching = false;
    bool followsTempo = false, locksPhase = false, keyLock = true, slip = false;
    double seconds = 0, slipSeconds = 0, rate = 0;
    double loopStart = 0, loopBeats = 0;                // of the track; loopBeats 0: no loop is on
    double phaseOffset = 0;

    /** A bend doesn't count: this is the speed to come back to. */
    bool isMoving() const                               { return isPlaying || isBraking || isScratching; }
    bool isLooping() const                              { return loopBeats > 0; }
};

/** Follows one deck: reads the snapshot as soon as it includes the last command, and until then goes by what the
    commands will do. */
class DeckWatch
{
public:
    DeckWatch (EngineLink& l, int index) : link (l), deck (index) {}

    /** After the link got a new snapshot. */
    void refresh (const BeatGrid&);

    /** Sends a command and notes what it does. False if the engine takes no more. */
    template <typename Change>
    bool send (engine::Command::What what, Change change)
    {
        if (! link.send (std::move (what))) return false;
        lastCommand = link.lastSent();
        change (now);
        return true;
    }
    bool send (engine::Command::What what)              { return send (std::move (what), [] (DeckNow&) {}); }

    const DeckNow& operator*() const                    { return now; }
    const DeckNow* operator->() const                   { return &now; }

private:
    EngineLink& link;
    const int deck;
    std::uint32_t lastCommand = 0;
    Frame seenAt = 0;
    DeckNow now;
};
}
