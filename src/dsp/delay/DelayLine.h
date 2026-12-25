#pragma once

#include <algorithm>
#include <bit>
#include <cstddef>
#include <vector>

namespace spritz::dsp
{
/** A single-channel delay with whole-sample and interpolated reads. */
class DelayLine
{
public:
    /** Allocates room for delays up to and including maxDelay samples. */
    void prepare (int maxDelay)
    {
        data.assign (std::bit_ceil ((std::size_t) maxDelay + 4), 0.0f);
        mask = data.size() - 1;
        writeIndex = 0;
    }

    void reset()                        { std::fill (data.begin(), data.end(), 0.0f); }

    void push (float x)
    {
        writeIndex = (writeIndex + 1) & mask;
        data[writeIndex] = x;
    }

    /** A delay of zero returns the sample just pushed. */
    float read (int delay) const        { return data[(writeIndex - (std::size_t) delay) & mask]; }

    /** Four-point Hermite interpolation. The delay must be at least one sample. */
    float read (double delay) const
    {
        const int whole = (int) delay;
        const float t = (float) (delay - whole);
        const float xm1 = read (whole - 1), x0 = read (whole), x1 = read (whole + 1), x2 = read (whole + 2);
        const float c = 0.5f * (x1 - xm1), v = x0 - x1, w = c + v, a = w + v + 0.5f * (x2 - x0), b = w + a;
        return ((a * t - b) * t + c) * t + x0;
    }

private:
    std::vector<float> data;
    std::size_t mask = 0, writeIndex = 0;
};
}
