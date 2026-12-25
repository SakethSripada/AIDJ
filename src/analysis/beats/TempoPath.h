#pragma once

#include "analysis/beats/SteadyGrid.h"
#include "music/BeatGrid.h"

namespace spritz::analysis
{
/** When each beat is, for music at any tempo. */
struct TempoPath
{
    enum class Kind { steady, stepped, played };       // one tempo; several, each to a click; by people

    Kind kind = Kind::steady;
    std::vector<BeatGrid::Anchor> anchors;              // numbered from anywhere
    double jitter = 0;                                  // seconds by which single attacks miss it, typically
    double clarity = 0;                                 // see SteadyGrid
};

/** Nothing if there are too few beats. `lag` is by how many seconds the beats tend to come late. */
std::optional<TempoPath> findTempoPath (const OnsetCurve&, std::span<const HeardBeat> heard, double lag);

/** The next best round tempo, if the measured one can't be told from it: whole numbers first, then
    halves, tenths and so on. */
BeatLine snapTempo (const OnsetCurve&, const SteadyGrid&);
}
