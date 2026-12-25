#pragma once

#include "analysis/beats/BeatLine.h"
#include "analysis/beats/OnsetCurve.h"
#include <optional>

namespace spritz::analysis
{
/** A stretch of music played to a click. */
struct SteadyGrid
{
    BeatLine line;
    double firstBeat = 0, lastBeat = 0;         // what it was measured on
    double jitter = 0;                          // seconds by which single attacks miss the line, typically
    double clarity = 0;                         // how far the attacks stand out from what is between them
    double tempoError = 0;                      // standard error of the measured tempo, in BPM
};

struct SteadyOptions
{
    double lag = 0;                             // seconds by which the given beats tend to come late
    int blockBeats = 32;                        // the line has to hold in each block of this many
    double tolerance = 0.003;                   // seconds that a block may be off
};

/** A line that explains the attacks from the first of the beats to the last, or nothing if the tempo
    changes on the way. The beats only show where to look; what is measured are the attacks. */
std::optional<SteadyGrid> fitSteadyGrid (const OnsetCurve&, std::span<const HeardBeat>, const SteadyOptions&);

/** Follows a line to both sides for as long as attacks keep falling on it. Quiet stretches don't end it, but
    attacks that are clear and elsewhere do. Stays between two times in seconds. */
SteadyGrid extended (const OnsetCurve&, SteadyGrid, double from, double to);

/** Where the attacks are on average, in seconds from the beats of a line, and how far they stand out. */
struct Fold { double offset = 0, clarity = 0; };
Fold foldAt (const std::vector<float>& curve, const BeatLine&, double firstBeat, int count, double reach);
Fold foldAt (const std::vector<float>& curve, std::span<const double> times, double reach);

/** Moves a line by up to 4 ms so that its beats are where the kicks begin. */
BeatLine placedOnKicks (const OnsetCurve&, BeatLine, double firstBeat, double lastBeat);
}
