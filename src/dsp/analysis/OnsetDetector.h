#pragma once

#include "dsp/sample/SampleBuffer.h"

namespace spritz::dsp
{
struct Onset
{
    std::int64_t frame = 0;
    float strength = 0;                                 // how far it stands out; see minimumStrength
};

/** Where the hits in a recording are, and how fast it is likely to be. */
struct RhythmAnalysis
{
    /** Every candidate, however faint, in order of time. Choosing among them by strength is
        cheap enough to do while a sensitivity control moves. */
    std::vector<Onset> onsets;

    /** How much new sound there is, evenly over time. Frame n is at n / curveRate seconds. */
    static constexpr double curveRate = 200;
    std::vector<float> curve;

    double beatsPerMinute = 0;                          // 0 when there is no pulse to find
    std::int64_t numFrames = 0;
    double sampleRate = 48000;
};

/** The strength an onset needs at a sensitivity from 0 to 100. */
float minimumStrength (float sensitivity);

/** Message or background thread. Finds onsets with SuperFlux (Böck and Widmer, DAFx-13), which
    ignores vibrato and swells, then moves each to the sample where the sound begins. */
RhythmAnalysis analyzeRhythm (const SampleBuffer&);
}
