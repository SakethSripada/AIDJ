#pragma once

#include "dsp/delay/FixedSincTable.h"
#include <algorithm>
#include <bit>
#include <cstddef>

namespace spritz::dsp
{
/** A single-channel delay for reads that recirculate or are modulated, where four-point
    interpolation would dull the sound a little on every pass. The start of the ring is
    repeated after its end, so any short stretch can be read as one contiguous run. */
class SincDelayLine
{
public:
    static constexpr int maxRun = 32;

    /** The shortest interpolated delay: a kernel needs samples on both sides. */
    static constexpr double minInterpolatedDelay = 8.0;

    void prepare (int maxDelay)
    {
        table = &FixedSincTable<numTaps>::shared();
        const auto size = std::bit_ceil ((std::size_t) maxDelay + 2 * maxRun);
        data.assign (size + maxRun, 0.0f);
        mask = size - 1;
        writeIndex = 0;
    }

    void reset()                            { std::fill (data.begin(), data.end(), 0.0f); }
    std::size_t storageSize() const         { return data.size(); }

    /** Clears part of the storage, for spreading a reset over many blocks. */
    void clearRange (std::size_t start, std::size_t count)
    {
        if (start < data.size())
            std::fill_n (data.begin() + (std::ptrdiff_t) start, std::min (count, data.size() - start), 0.0f);
    }

    void push (float x)
    {
        writeIndex = (writeIndex + 1) & mask;
        store (writeIndex, x);
    }

    /** Pushes up to maxRun samples. */
    void push (const float* x, int count)
    {
        const auto start = (writeIndex + 1) & mask;

        // Clear of both ends of the ring there is nothing to wrap or repeat.
        if (start >= (std::size_t) maxRun && start + (std::size_t) count <= mask + 1)
        {
            std::copy_n (x, count, data.data() + start);
            writeIndex = start + (std::size_t) count - 1;
            return;
        }

        for (int i = 0; i < count; ++i)
            push (x[i]);
    }

    /** A delay of zero returns the sample just pushed. */
    float read (int delay) const            { return data[(writeIndex - (std::size_t) delay) & mask]; }

    /** Up to maxRun consecutive samples, the first of them `delay` samples old. */
    const float* run (int delay) const      { return data.data() + ((writeIndex - (std::size_t) delay) & mask); }

    /** The delay must be at least minInterpolatedDelay. */
    float read (double delay, int cutoff = 0) const
    {
        // Rounds up. std::ceil is a library call on baseline x86, and this runs for every sample.
        const int whole = (int) delay, older = whole + (whole < delay ? 1 : 0);
        const double fraction = older - delay;

        if (fraction == 0.0 && cutoff == 0)
            return read (older);

        constexpr int before = numTaps / 2 - 1;
        return table->read (run (older + before) + before, fraction, cutoff);
    }

    /** For any delay down to one sample. Below ten it goes over to four points, which take a little
        off the top octave. */
    float readNear (double delay) const
    {
        if (delay >= minInterpolatedDelay + 2.0)
            return read (delay);

        const double near = std::max (1.0, delay);
        const int newer = (int) near;
        const float t = (float) (near - newer);
        const float a = read (newer - 1), b = read (newer), c = read (newer + 1), d = read (newer + 2);
        const float cubic = t * (t - 1.0f) * ((t + 1.0f) * d - (t - 2.0f) * a) * (1.0f / 6.0f)
                          + (t + 1.0f) * (t - 2.0f) * ((t - 1.0f) * b - t * c) * 0.5f;

        if (delay <= minInterpolatedDelay)
            return cubic;

        return cubic + (float) (delay - minInterpolatedDelay) * 0.5f * (read (delay) - cubic);
    }

    int cutoffFor (double speed) const      { return table->cutoffFor (speed); }

private:
    static constexpr int numTaps = 16;

    void store (std::size_t index, float x)
    {
        data[index] = x;

        if (index < (std::size_t) maxRun)
            data[mask + 1 + index] = x;
    }

    const FixedSincTable<numTaps>* table = nullptr;
    std::vector<float> data;
    std::size_t mask = 0, writeIndex = 0;
};
}
