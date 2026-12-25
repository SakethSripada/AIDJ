#pragma once

#include "dsp/sample/SampleBuffer.h"
#include <optional>

namespace spritz::dsp
{
struct PitchEstimate
{
    double semitones = 0;                               // as a MIDI note, with cents after the point
    double hz = 0;
    float clarity = 0;                                  // 0 to 1; how close to perfectly periodic
};

/** Message or background thread. Finds the note a sample settles on, between 25 Hz and 2.5 kHz,
    or nothing if it has no clear pitch. Follows McLeod and Wyvill, "A Smarter Way to Find Pitch". */
std::optional<PitchEstimate> detectRootPitch (const SampleBuffer&);
}
