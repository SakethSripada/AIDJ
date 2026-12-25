#pragma once

#include "music/Stem.h"
#include "plan/SetPlan.h"
#include <limits>
#include <string_view>

/** What the styles are written with. Everything here counts in bars of the mix. */
namespace spritz::plan::writing
{
/** Silence, where a value is in decibels. */
inline constexpr float off = -std::numeric_limits<float>::infinity();

/** One of the two tracks, as it runs through the mix. */
class Side
{
public:
    Side (const Track&, const Item*, double barOfTrack);

    bool hasStems() const                       { return stems; }
    double bpm() const;                         // as it counts in the set, 0 if it isn't known
    std::optional<Key> key() const;             // after transposing, if it is certain enough to matter

    /** Whether somebody sings there for longer than passes unnoticed. */
    bool sings (double startBar, double endBar) const;
    /** The phrase that is being sung at a bar, or an empty one there. */
    BeatSpan phraseAt (double bar) const;       // in bars
    /** Where the first phrase begins that starts at a bar or after it; infinity if there is none. */
    double nextPhrase (double bar) const;
    /** 0 to 1, how much of its usual level a stem has there; 1 if nobody knows. */
    float activity (Stem, double startBar, double endBar) const;
    /** Until the track runs out. */
    double barsLeft() const;

private:
    double toMix (double trackBeat) const       { return (trackBeat / 4 - origin) * ratio; }
    double toTrack (double bar) const           { return (origin + bar / ratio) * 4; }

    const TrackAnalysis* analysis;
    double origin, ratio;
    int semitones;
    bool stems;
};

/** Writes the curve of one lane from left to right. What doesn't fit into the mix is cut off, so that a
    style works at any length. */
class Line
{
public:
    Line (Curve& c, double mixBars, bool inDecibels) : curve (c), bars (mixBars), isGain (inDecibels) {}

    Line& at (double bar, float value)          { return glide (bar, bar, value, Curve::Shape::jump); }
    /** Holds until the first bar and arrives at the second. */
    Line& glide (double startBar, double endBar, float value, Curve::Shape = Curve::Shape::glide);

private:
    Curve& curve;
    double bars;
    bool isGain;
};

struct Pair
{
    Pair (Mix&, const Track& from, const Track& to, const SetPlan&);

    Mix& mix;
    Side from, to;
    double bars, change;                        // length, and where the new track takes over
    bool keysClash = false;
    double tempoStep = 0;                       // how much faster the new one is: 0.03 is 3 %

    /** Gains in decibels; the first value holds from the start. */
    Line out (std::string_view lane, float first)       { return line (mix.outLanes, lane, first, true); }
    Line in (std::string_view lane, float first)        { return line (mix.inLanes, lane, first, true); }
    /** Everything else, in its own unit. */
    Line outValue (std::string_view lane, float first)  { return line (mix.outLanes, lane, first, false); }
    Line inValue (std::string_view lane, float first)   { return line (mix.inLanes, lane, first, false); }

    /** The new track isn't heard before this bar. */
    void enterAt (double bar)                   { in ("vol", off).at (bar, 0); }
    /** The low end changes hands within the last beat before a bar. */
    void swapLows (double bar);
    /** Where the new voice comes in if the new track is there from `bar` on: with the pickup of its line if
        that is at most `early` bars long and nobody else sings by then, and never for the last words of one. */
    double voiceEntersAt (double bar, double early) const;
    /** One lead voice at a time, for tracks that have stems. */
    void keepOneVoice();
    bool bothSing (double startBar, double endBar) const { return from.sings (startBar, endBar) && to.sings (startBar, endBar); }

private:
    Line line (std::vector<Lane>&, std::string_view, float first, bool isGain);
};

// The writers, grouped by what they have in common ---------------------------------------------------
using Writer = void (Mix&, const Track&, const Track&, const SetPlan&);

Writer bassSwap, longBlend, shortBlend, loopOut, loopIn, filterFade;                    // Blends.cpp
Writer drumsOnly, drumBridge, vocalOver, vocalBridge, vocalHandOff, stemRelay;          // Parts.cpp
Writer breakdownSwap, dropSwap, doubleDrop;                                             // Drops.cpp
Writer cut, echoOut, loopRoll, brake, spinback, tempoReset;                             // Exits.cpp
}
