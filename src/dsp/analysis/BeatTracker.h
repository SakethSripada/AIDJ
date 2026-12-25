#pragma once

#include "dsp/analysis/OnsetDetector.h"

namespace spritz::dsp
{
/** The beats of a whole song or a loop. */
struct BeatAnalysis
{
    std::vector<double> beats;                          // seconds, one after another without gaps
    int firstDownbeat = 0;                              // which of them starts a bar of four
    double beatsPerMinute = 0;                          // over all of them; 0 when there is no pulse
    bool isSteady = false;                              // as if played to a click; the beats are then exactly even
    float confidence = 0;                               // 0 to 1; how much of what happens falls on or between the beats
};

/** Message or background thread. Finds the path through the onsets that is both strong and even
    (Ellis, "Beat Tracking by Dynamic Programming", 2007), then an exact grid if the music has one. */
BeatAnalysis trackBeats (const SampleBuffer&, const RhythmAnalysis&);
}
