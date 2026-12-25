#pragma once

#include "EqTypes.h"
#include <array>
#include <cstdint>

namespace spritz::dsp::eq
{
/** Turns the level around a band into the share of its dynamic range to apply, once per tick.

    The range is reached when the level is that many dB above the threshold, so a cut with
    enough range holds the band at the threshold. */
class BandDynamics
{
public:
    void prepare (double ticksPerSecond);
    void reset();

    /** Takes the highest level since the last tick and returns the gain change in dB. */
    double nextGainDb (double peak, const BandSettings&);

private:
    /** Rectified audio falls to zero every half cycle. Holding its peak for longer than
        that keeps the gain steady within a note, which is what keeps bass clean. */
    class PeakHold
    {
    public:
        void prepare (int lengthInTicks);
        void reset()                                { count = 0; }
        double next (double value);

    private:
        struct Entry { double value; std::int64_t expires; };
        std::array<Entry, 256> entries {};          // decreasing in value, oldest first
        std::size_t first = 0, count = 0;
        std::int64_t now = 0;
        int length = 1;
    };

    /** A one-pole coefficient that is only worked out again when its time changes. */
    struct Timing
    {
        double milliseconds = -1, coefficient = 1;
        double at (double newMilliseconds, double ticksPerSecond);
    };

    PeakHold hold;
    Timing attack, release;
    double tickRate = 3000, averageDb = 0, releasing = 0, smoothed = 0, averaging = 0;
    int ticksHeard = 0;
};
}
