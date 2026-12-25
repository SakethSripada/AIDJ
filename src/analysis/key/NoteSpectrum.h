#pragma once

#include "dsp/sample/SampleBuffer.h"
#include <vector>

namespace spritz::analysis
{
/** How loud each quarter tone is, five times a second: a constant-Q transform, whose windows are as long as
    a tone needs, longer for low ones. Made as the key model was trained (librosa.cqt, 24 bins an octave from
    65 Hz, hop 8820 at 44.1 kHz). */
struct NoteSpectrum
{
    static constexpr int numBins = 105, binsPerOctave = 24;
    static constexpr double lowestHz = 65, framesPerSecond = 5;

    std::size_t frames = 0;
    std::vector<float> values;                  // log (1 + magnitude), bin after bin, each over all frames

    /** `tuningCents` moves all bins, for music that isn't tuned to 440 Hz. */
    static NoteSpectrum of (const dsp::SampleBuffer&, double tuningCents = 0);
};
}
