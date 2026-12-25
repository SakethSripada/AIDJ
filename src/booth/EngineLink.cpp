#include "booth/EngineLink.h"
#include <algorithm>

namespace spritz::booth
{
bool EngineLink::send (engine::Command::What what)
{
    // 0 is for those who don't count.
    auto next = sequence + 1;
    if (next == 0) next = 1;
    if (! engine.send ({ std::move (what), engine::asSoonAsPossible, next })) return false;
    sequence = next;
    return true;
}

void EngineLink::refresh()
{
    picture = engine.snapshot();
    double sinceBlock = 0;

    if (clock && picture.hostTimeNs != 0)
    {
        // A clock that isn't the one of the device gives nonsense, and then the whole latency is the best guess.
        constexpr double longestBlock = 0.25;
        const double passed = (double) (std::int64_t) (clock() - picture.hostTimeNs) * 1.0e-9;
        if (passed >= 0 && passed < longestBlock) sinceBlock = passed;
    }

    heardLater = std::max (0.0, latency - sinceBlock);
}

void EngineLink::setLatency (double seconds, std::function<std::uint64_t()> clockNs)
{
    latency = std::clamp (seconds, 0.0, 1.0);
    clock = std::move (clockNs);
}

void EngineLink::setTempo (double bpm)
{
    if (send (engine::SetTempo { bpm, 0 })) expectTempo (bpm);
}

void EngineLink::releaseTempo()                         { send (engine::ReleaseTempo {}); }

bool EngineLink::planIsRunning() const
{
    return picture.frame < picture.plannedUntil
        || std::any_of (picture.decks.begin(), picture.decks.end(), [] (const engine::DeckState& d) { return ! d.isTaken && d.isPlaying; });
}
}
