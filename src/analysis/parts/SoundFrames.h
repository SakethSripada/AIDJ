#pragma once

#include "analysis/Analyzer.h"

namespace spritz::analysis
{
/** How loud 24 bands of pitch are, about 43 times a second. */
struct SoundFrames
{
    static constexpr int numBands = 24;
    using Bands = std::array<float, numBands>;          // mean squares of both channels

    std::vector<Bands> power;
    double perSecond = 43;

    static SoundFrames of (const Audio&);

    /** Hertz at the lower edge of a band. They get wider upwards, from 30 Hz to 16 kHz. */
    static double lowestOf (int band);
    /** The band that a frequency is in. */
    static int bandAt (double hz);

    /** The frame around a time, or the nearest there is. */
    std::size_t frameAt (double seconds) const;
};
}
