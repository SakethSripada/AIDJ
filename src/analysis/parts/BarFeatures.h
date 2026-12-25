#pragma once

#include "analysis/parts/SoundFrames.h"
#include "music/BeatGrid.h"

namespace spritz::analysis
{
/** What can be said about one bar without knowing the others. Levels are in dB. */
struct BarFeatures
{
    SoundFrames::Bands spectrum {};             // the mean level of each band
    float loudness = -100;                      // weighted as the ear does, close to LUFS
    float low = -100, middle = -100, high = -100;       // below 150 Hz, up to 2.5 kHz, above 4 kHz
    float kick = 0;                             // how much the lows jump up at the beats, 0 to 1
    float bass = -100;                          // the lows between the kicks
    float tones = -100;                         // from 200 Hz to 4 kHz, without what lasts only a moment
    float attacks = 0;                          // how much the amplitude above 5 kHz jumps up, summed over a second
    float busy = 0;                             // attacks in a second, at any pitch
    float rising = 0;                           // of the second half over the first, in dB, above 500 Hz
};

std::vector<BarFeatures> measureBars (const SoundFrames&, const BeatGrid&, int bars);
}
