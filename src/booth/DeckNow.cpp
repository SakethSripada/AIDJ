#include "booth/DeckNow.h"
#include <algorithm>
#include <cmath>

namespace spritz::booth
{
void DeckWatch::refresh (const BeatGrid& grid)
{
    const auto& snapshot = link.snapshot();
    const double passed = (double) std::max<Frame> (0, snapshot.frame - seenAt) / link.sampleRate();
    seenAt = snapshot.frame;

    if (lastCommand != 0 && ! link.hasDone (lastCommand))
    {
        if (now.isMoving()) now.seconds += passed * now.rate;
        now.slipSeconds += passed * now.rate;
        return;
    }

    const auto& d = snapshot.decks[(std::size_t) deck];
    now.track = d.track;
    now.isLoaded = d.isLoaded;
    now.isTaken = d.isTaken;
    now.isPlaying = d.isPlaying;
    now.isScratching = d.isScratching;
    now.isBraking = ! d.isPlaying && ! d.isScratching && d.rate != 0;
    now.followsTempo = d.followsTempo;
    now.locksPhase = d.locksPhase;
    now.keyLock = d.keyLock;
    now.slip = d.slip;
    now.seconds = d.sourceSeconds;
    now.slipSeconds = d.slip && grid.isValid() ? grid.secondsAt (d.slipBeat) : d.sourceSeconds;
    now.rate = d.rate;
    now.loopStart = d.loopStart;
    now.loopBeats = d.loopBeats;
    now.phaseOffset = d.phaseOffset;
}
}
