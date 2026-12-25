#pragma once

#include "analysis/Analyzer.h"
#include <span>
#include <vector>

namespace spritz::ui
{
/** How much of a track is heard, by band and by stem. */
struct SoundGains
{
    float low = 1, mid = 1, high = 1;
    std::array<float, numStems> stems { 1, 1, 1, 1 };

    bool hasAllStems() const                    { return stems == std::array<float, numStems> { 1, 1, 1, 1 }; }
};

/** The heights of a wave for a row of pixels of the screen, 0 to 1. */
struct BandColumns
{
    std::vector<float> low, mid, high;

    void clear (std::size_t width);

    /** Fills the pixels from `first` with the sound from `start` on, in seconds of the track. The pixels lie on
        a raster that is fixed to the track, so that they don't shimmer while the wave moves.
        `stem` picks one stem, -1 the whole. */
    void add (const analysis::Waveform&, int first, int count, double start, double secondsPerPixel, const SoundGains&, int stem = -1);

    /** A whole track in `width` pixels, as loud as it is on average there. Where a pixel holds many beats the peaks
        are the same everywhere, and every track would look like the next. */
    void addWhole (const analysis::Waveform&, std::size_t width);
};
}
