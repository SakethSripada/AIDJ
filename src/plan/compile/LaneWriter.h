#pragma once

#include "engine/CompiledPlan.h"
#include "plan/compile/Voice.h"
#include <map>

namespace spritz::plan
{
/** What a parameter of a voice does over its time, made of what the item, its mixes and the defaults say. */
class ParamCourse
{
public:
    ParamCourse (const Voice&, engine::ParamId);

    bool isMoved() const                        { return ! windows.empty() || base != info.defaultValue || factor != 1; }
    float valueAt (double setBeat) const;

    /** Points up to the end of the voice, the first one at `readyAt` so that nothing has to move when it starts. */
    void write (std::vector<engine::LanePoint>&, const TempoMap&, Frame readyAt) const;

private:
    /** A lane that decides between two beats of the set. Its bars count from `origin`. */
    struct Window { const Curve* curve; double origin, from, until; };

    float scaled (float laneValue) const        { return laneValue * factor; }
    const Window* windowAt (double setBeat) const;

    const engine::ParamInfo& info;
    std::vector<Window> windows;
    float base = 0, factor = 1;
    double start = 0;
};

/** Everything on a deck is set this long before a track starts there, or its first kick would be smoothed away. */
Frame lanesReadyBefore (double sampleRate);

/** All lanes of the decks. */
std::vector<engine::Lane> writeLanes (const Draft&, const TempoMap&);
}
