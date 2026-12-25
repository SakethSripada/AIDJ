#pragma once

#include "music/BeatGrid.h"
#include "music/Key.h"
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace spritz
{
/** A part of a track, from one phrase start to another. */
struct Section
{
    enum class Kind : std::uint8_t { intro, verse, build, drop, breakdown, outro };

    Kind kind = Kind::verse;
    int bar = 0, bars = 0;                      // counted from 0 here; people and agents see them from 1
    float energy = 5;                           // 1 to 10
    bool hasDrums = true, hasBass = true, hasVocals = false;
    float confidence = 0;                       // 0 to 1

    int end() const                             { return bar + bars; }
    bool operator== (const Section&) const = default;
};

std::string_view nameOf (Section::Kind);
std::optional<Section::Kind> sectionKind (std::string_view);

struct BeatSpan
{
    double start = 0, end = 0;                  // in beats of the track
    bool operator== (const BeatSpan&) const = default;
};

/** Everything that is known about how a track sounds. Bars and beats are the track's own. */
struct TrackAnalysis
{
    static constexpr int currentVersion = 1;
    int version = currentVersion;

    double seconds = 0;
    BeatGrid grid;
    float gridConfidence = 0;                   // below 0.6: only short transitions make sense

    std::optional<Key> key;
    float keyConfidence = 0;
    float tuningCents = 0;                      // from A = 440 Hz

    float loudness = -14;                       // LUFS of the loud sections, which is what gets matched
    float integratedLoudness = -14, truePeak = 0;
    float energy = 5;                           // of the loud sections, 1 to 10

    int bars = 0;                               // whole bars from beat 0 to the end of the audible sound
    double audibleStart = 0, audibleEnd = 0;    // seconds
    std::vector<Section> sections;              // in order, without gaps, from bar 0
    std::vector<int> phrases;                   // bars at which a phrase starts, usually every 8
    std::vector<float> barEnergy;               // one for each bar, 1 to 10

    /** Per bar and stem, 0 to 1, how much of its usual level it has. Measured on the stems if there
        are any, otherwise estimated from frequency bands, which stemActivityIsEstimated says. */
    std::vector<std::vector<float>> stemActivity;
    bool stemActivityIsEstimated = true;

    std::vector<BeatSpan> vocals;               // sung or spoken phrases, short gaps closed

    bool operator== (const TrackAnalysis&) const = default;
};

/** The gain that brings the loud parts of a track to the level that all tracks share. That is -14 LUFS, which
    leaves room for two of them at once below the limiter. */
float matchingGain (const TrackAnalysis&);
}
