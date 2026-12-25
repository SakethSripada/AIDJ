#pragma once

#include "engine/Parameters.h"
#include "media/PcmAsset.h"
#include "music/BeatGrid.h"
#include "music/TempoMap.h"
#include <vector>

/** What the audio thread plays. Made by plan::compile from the agent's document, never changed. */
namespace spritz::engine
{
/** The engine renders blocks of exactly this many frames, at multiples of it. */
inline constexpr int quantum = 64;

/** A stretch of the tape. The tape is the track as it will be heard, without jumps: loops and jumps
    are spans, and the reader joins them with a short crossfade that ends at the seam. */
struct TapeSpan
{
    double tapeStart = 0, sourceStart = 0, length = 0;      // frames; length of one round
    int repeats = 1;
    float fadeFrames = 220;

    double tapeEnd() const                      { return tapeStart + length * repeats; }
};

/** Which frame of the tape is heard at a beat of the set. Straight lines between anchors. */
struct TapeAnchor { double setBeat = 0, tapeFrame = 0; };

enum class Pitch : std::uint8_t
{
    keyLocked,                                  // tempo changes don't change the pitch
    vinyl                                       // they do, as on a turntable; also for brakes and spinbacks
};

/** One track playing on one deck for some time. */
struct Segment
{
    std::uint64_t id = 0;                       // the same id at the same position in the next plan plays on without a seam
    Frame start = 0, end = 0;
    AssetRef asset;
    std::uint64_t track = 0;                    // for display
    std::vector<TapeAnchor> anchors;            // at least two, set beats strictly increasing
    std::vector<TapeSpan> tape;                 // in order, without gaps
    Pitch pitch = Pitch::keyLocked;
    float fadeIn = 88, fadeOut = 220;           // frames; the one ends at `start`, the other at `end`
    BeatGrid grid;                              // of the track: for display, and for hands that take the deck
    float gain = 1;                             // matches the loudness of tracks
};

struct LanePoint
{
    /** How the value gets from this point to the next. */
    enum class Curve : std::uint8_t
    {
        hold,
        linear,
        smooth,                                 // slow start and end
        geometric,                              // equal ratios: decibels and octaves. Silence counts as -60 dB
        equalPowerIn, equalPowerOut             // for gains: a sine or cosine quarter
    };

    Frame at = 0;
    float value = 0;
    Curve curve = Curve::hold;
};

/** The way of one parameter through the set. Before the first point it has the first value. A parameter
    without a lane has the default, or the value from ParamInfo. */
struct Lane
{
    ParamId id;
    std::vector<LanePoint> points;              // in order of time
};

/** A one-shot sound, such as an impact or a voice tag. */
struct Hit
{
    std::uint64_t id = 0;
    Frame at = 0, length = 0;
    AssetRef asset;
    Frame offset = 0;                           // into the sound
    float gain = 1;
};

struct CompiledPlan
{
    std::uint64_t revision = 0;

    /** From this frame on it applies. Before, it equals the plan it was made from. A multiple of quantum. */
    Frame validFrom = 0;

    /** Up to here there is planned music. After it, whatever plays goes on in a loop, never silence. */
    Frame plannedUntil = 0;

    TempoMap tempo;
    std::vector<std::vector<Segment>> decks;    // by deck, in order of time, not overlapping on one deck
    std::vector<Lane> lanes;
    std::vector<Hit> hits;
};
}
