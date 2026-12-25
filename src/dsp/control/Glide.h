#pragma once

#include "dsp/control/Curve.h"
#include <algorithm>
#include <cstdint>

namespace spritz::dsp
{
/** A pitch in semitones that moves to each new target over an exact number of samples. */
class Glide
{
public:
    void jumpTo (double pitch)              { from = to = pitch; position = length = 0; }

    /** Starts from wherever the pitch is now. A curve from -1 to 1 moves early for positive
        values and late for negative ones. */
    void glideTo (double pitch, std::int64_t samples, double curve)
    {
        from = value();
        to = pitch;
        length = std::max<std::int64_t> (0, samples);
        position = 0;
        bend = 8.0 * curve;
    }

    void advance (std::int64_t samples)     { position = std::min (length, position + samples); }

    double value() const                    { return valueAfter (0); }
    double valueAfter (std::int64_t samples) const
    {
        const auto p = position + samples;
        return p >= length ? to : from + (to - from) * exponentialCurve ((double) p / (double) length, bend);
    }

    double target() const                   { return to; }

    /** Zero once the pitch has arrived. */
    std::int64_t samplesLeft() const        { return length - position; }

private:
    double from = 60, to = 60, bend = 0;
    std::int64_t length = 0, position = 0;
};
}
