#pragma once

#include "engine/CompiledPlan.h"
#include "plan/compile/Voice.h"
#include <map>

namespace aidj::plan
{
/** The gain that brings the loud parts of a track to the level that all tracks share. That is -14 LUFS, which
    leaves room for two of them at once below the limiter. */
float matchingGain (const TrackAnalysis&);

/** What a parameter of a voice does over its time, made of what the item, its mixes and the defaults say. */
class ParamCourse
{
public:
    ParamCourse (const Voice&, engine::ParamId);

    bool isMoved() const                        { return ! windows.empty() || base != info.defaultValue; }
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

/** All lanes of the decks. */
std::vector<engine::Lane> writeLanes (const Draft&, const TempoMap&);
}
