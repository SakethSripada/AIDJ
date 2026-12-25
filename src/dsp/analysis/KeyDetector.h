#pragma once

#include "dsp/sample/SampleBuffer.h"
#include <optional>

namespace spritz::dsp
{
struct KeyEstimate
{
    int root = 0;                                       // 0 is C, 11 is B
    bool isMinor = false;
    double tuning = 0;                                  // cents above concert pitch, -50 to 50
    float confidence = 0;                               // 0 to 1; how clearly it wins over the next best key
};

/** Message or background thread. The key that the notes of a recording fit best, or nothing when
    there are hardly any, as in a drum loop. */
std::optional<KeyEstimate> detectKey (const SampleBuffer&);
}
