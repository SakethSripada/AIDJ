#pragma once

#include "dsp/delay/FixedSincTable.h"
#include <array>
#include <vector>

namespace spritz::session
{
/** Stereo sound from one fixed sample rate to another. Put frames in, take converted ones out. With equal
    rates it hands on exactly what it got. */
class RateConverter
{
public:
    /** Allocates. `mostAtOnce` counts input frames that wait inside. */
    void prepare (double inputRate, double outputRate, int mostAtOnce);
    /** Back to silence. */
    void reset();

    /** How many more input frames have to come before so many can be taken out. */
    int missingFor (int outputFrames) const;
    int available() const;                              // output frames

    void put (const float* left, const float* right, int frames) noexcept;      // null: silence
    void take (float* left, float* right, int frames) noexcept;                 // null: thrown away

    /** Input frames that lie between what goes in and what comes out. */
    double latency() const                              { return reach; }
    /** Input frames that were put in and not yet used. */
    double waiting() const                              { return filled - reach - position; }

private:
    static constexpr int numTaps = 32;
    using Table = dsp::FixedSincTable<numTaps>;

    std::array<std::vector<float>, 2> buffer;
    int filled = 0;                                     // frames in the buffer
    double position = 0, step = 1;                      // of the next output frame, in the buffer
    int cutoff = 0;
    bool isSameRate = true;
    int reach = 0;                                      // of the kernel, to either side
    const Table* table = nullptr;

    void forgetUsed() noexcept;
};
}
