#pragma once

#include "critic/measure/Harmony.h"
#include "critic/measure/Timing.h"
#include "critic/measure/Voices.h"

/** What can go wrong with a mix, one function for each fault. All of them say something about a clean mix
    too, except where there is nothing to measure. Beats and bars are those of the mix. */
namespace spritz::critic
{
/** Everything that was measured. */
struct Evidence
{
    explicit Evidence (const Scene&);

    const Scene& scene;
    Heard heard;
    Timing timing;
    Harmony harmony;
    Voices voices;
};

enum class Aspect : std::uint8_t { beat, low, harmony, voice, level, form };
inline constexpr int numAspects = 6;

/** A finding, and how good that is from 1, nothing to complain about, over 0.5, where a warning becomes a
    fault, to 0. */
struct Judged
{
    Finding finding;
    double quality = 1;
    Aspect aspect = Aspect::beat;
};

using Judgment = std::optional<Judged>;

Judgment beatOffset (const Evidence&);          // Beat.cpp
Judgment downbeatOffset (const Evidence&);
Judgment phraseOffset (const Evidence&);
Judgment stretch (const Evidence&);
Judgment tooLong (const Evidence&);

Judgment vocalClash (const Evidence&);          // Voice.cpp
Judgment voiceCut (const Evidence&);

Judgment bassClash (const Evidence&);           // Low.cpp
Judgment bassGap (const Evidence&);

Judgment keyClash (const Evidence&);            // Tone.cpp
Judgment mud (const Evidence&);

Judgment loudnessStep (const Evidence&);        // Level.cpp
Judgment energyHole (const Evidence&);
Judgment silence (const Evidence&);
Judgment clipping (const Evidence&);
Judgment cutTail (const Evidence&);

Judgment balance (const Evidence&);             // Layer.cpp

/** For a layer: a cure in the words of its script instead of that for a mix. */
std::string layerAdvice (const Evidence&, const Finding&);

/** All of them that matter for a mix, or for a layer, worst first. */
std::vector<Judged> judge (const Evidence&);

// What they are written with --------------------------------------------------------------------------

/** Up to `good` it is fine, over `bad` it is a fault. */
struct Limits { double good, bad; };
Finding::Level levelFor (double value, Limits);
double qualityFor (double value, Limits);
Judged judged (std::string id, Aspect, double value, Limits);

std::string barAt (double beat);                // "9", or "9.3" for its third beat
std::string barsFrom (double startBeat, double endBeat);        // "from bar 9 to 11"
std::string inBars (double beats);              // "2.5 bars"

/** Styles that take the beat or the bass away on purpose, for a while. */
bool holdsBack (const Scene&);
}
