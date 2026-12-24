#pragma once

#include "engine/CompiledPlan.h"
#include "plan/compile/Voice.h"

namespace aidj::plan
{
/** A time in which the record turns at a speed of its own, from the lane "platter". Beats of the set. */
struct PlatterRun
{
    double start = 0, end = 0;
    std::vector<Timeline::Place::Point> points;     // where the track is meanwhile, closely spaced
};

std::vector<PlatterRun> platterRuns (const Voice&);

/** Where the track is throughout, for the timeline. */
std::vector<Timeline::Place::Point> pathOf (const Voice&, const std::vector<PlatterRun>&);

/** The gain that brings the loud parts of a track to the level that all tracks share. That is -14 LUFS, which
    leaves room for two of them at once below the limiter. */
float matchingGain (const TrackAnalysis&);

/** The voice as segments for a deck: usually one, and one more for each time the platter does what it wants. */
std::vector<engine::Segment> segmentsOf (const Voice&, const std::vector<PlatterRun>&, const TempoMap&, AssetRef);

/** Segments of an item or layer have ids that stay the same when something else in the plan changes. */
std::uint64_t segmentId (int voice, int part, int version = 0);
int versionOf (std::uint64_t segmentId);
}
