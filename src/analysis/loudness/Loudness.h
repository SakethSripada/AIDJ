#pragma once

#include "analysis/Analyzer.h"

namespace spritz::analysis
{
/** All of it to ITU-R BS.1770 and EBU R 128. */
struct Loudness
{
    float integrated = -100;                    // LUFS, over the whole track
    float loudSections = -100;                  // LUFS, where the track is as loud as it gets for a while
    float truePeak = -100;                      // dB, between the samples too
};

/** Two tracks matched by their integrated loudness are not equally loud where they are mixed, if one has a
    long breakdown. The loud sections are all stretches of 3 s that are nearly as loud as the loudest tenth. */
Loudness measureLoudness (const Audio&);
}
