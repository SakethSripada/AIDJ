#pragma once

#include "dsp/sample/SampleBuffer.h"
#include <cstddef>
#include <span>
#include <vector>

namespace spritz::analysis
{
/** How loud 128 bands of pitch are, 50 times a second: what the beat model listens to. The numbers are
    the ones it was trained with (Foscarin et al., "Beat This!", ISMIR 2024). */
struct MelSpectrogram
{
    static constexpr int numBands = 128;
    static constexpr double sampleRate = 22050, framesPerSecond = 50, lowestHz = 30, highestHz = 11000;

    std::vector<float> values;                  // frame after frame, log (1 + 1000 * magnitude)

    std::size_t frames() const                              { return values.size() / numBands; }
    std::span<const float> frame (std::size_t i) const      { return { values.data() + i * numBands, numBands }; }

    /** Hertz at the middle of a band. */
    static double centerOf (int band);

    /** From mono sound at sampleRate. Frame i is centered on i / framesPerSecond seconds. */
    static MelSpectrogram of (std::span<const float> mono);

    /** From sound at any rate. */
    static MelSpectrogram of (const dsp::SampleBuffer&);
};
}
