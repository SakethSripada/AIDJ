#pragma once

#include "dsp/delay/SincDelayLine.h"
#include <array>
#include <cstdint>

namespace spritz::dsp
{
/** The reverbs work on 16 parallel lanes, up to 32 samples at a time. Those samples lie on a
    fixed grid that starts at reset(), so host block sizes don't affect the result. */
inline constexpr std::size_t numLanes = 16;
inline constexpr int gridSize = SincDelayLine::maxRun;

using LaneLengths = std::array<int, numLanes>;

struct StereoGrid
{
    alignas (32) std::array<float, gridSize> left, right;
};

struct alignas (32) LaneBlock
{
    std::array<std::array<float, gridSize>, numLanes> lanes;
    std::array<float, gridSize>& operator[] (std::size_t i)                 { return lanes[i]; }
    const std::array<float, gridSize>& operator[] (std::size_t i) const     { return lanes[i]; }
};

/** Mixes every lane with every other by rotating pairs of them through the same angle. At 45
    degrees each lane ends up as an equal mix of all 16. The energy stays the same once the
    result is multiplied by the fourth power of the angle's cosine, which is left to the
    caller because lanes usually have a gain to apply anyway. */
inline void rotateLanes (LaneBlock& block, int count, float tangent)
{
    for (std::size_t distance = 1; distance < numLanes; distance *= 2)
        for (std::size_t i = 0; i < numLanes; ++i)
            if ((i & distance) == 0)
            {
                float* a = block[i].data();
                float* b = block[i + distance].data();

                for (int n = 0; n < count; ++n)
                {
                    const float x = a[n], y = b[n];
                    a[n] = x + tangent * y;
                    b[n] = tangent * x - y;
                }
            }
}

/** Puts each input channel on eight of the lanes, with its energy intact. */
inline void spreadToLanes (const float* left, const float* right, LaneBlock& block, int count)
{
    for (std::size_t i = 0; i < numLanes; ++i)
        for (int n = 0; n < count; ++n)
            block[i][(std::size_t) n] = (i % 2 == 0 ? left : right)[n] * 0.35355339f;
}

/** Adds the lanes up to left and right with two patterns of signs. The patterns have as many
    equal signs as opposite ones, so lanes that carry unrelated sound give unrelated channels.
    They are also bent functions, as far as can be from any row of a Hadamard matrix. A row of
    that matrix would undo the last mix and leave a single lane. */
inline void collectLanes (const LaneBlock& block, float* left, float* right, int count)
{
    constexpr std::array<float, numLanes> leftSigns  { 1, 1, 1, -1, 1, 1, 1, -1, 1, 1, 1, -1, -1, -1, -1, 1 };
    constexpr std::array<float, numLanes> rightSigns { 1, 1, -1, -1, 1, -1, -1, 1, 1, 1, 1, 1, 1, -1, 1, -1 };
    std::fill_n (left, count, 0.0f);
    std::fill_n (right, count, 0.0f);

    for (std::size_t i = 0; i < numLanes; ++i)
        for (int n = 0; n < count; ++n)
        {
            left[n] += 0.25f * leftSigns[i] * block[i][(std::size_t) n];
            right[n] += 0.25f * rightSigns[i] * block[i][(std::size_t) n];
        }
}

/** Which part of the grid is being processed. */
struct GridSpan
{
    int offset = 0, count = 0;
};

/** The change from one set of delay lengths to the next. The gains add up to one, not to
    constant power, because the reads feed back: that way a change can never add energy. */
struct LengthFade
{
    bool active = false;
    float start = 0, step = 0;          // weight of the next set at the grid's first sample

    float weight (int gridPosition) const   { return start + step * (float) (gridPosition + 1); }
};

/** Holds a set of delay lengths and fades to new ones. A request that arrives during a fade
    waits for it to finish. */
template <typename Lengths>
class FadingLengths
{
public:
    void prepare (double sampleRate, double seconds)    { stepPerSample = (float) (1.0 / (sampleRate * seconds)); }
    void request (const Lengths& lengths)               { wanted = lengths; }
    void snap()                                         { now = next = wanted; fade = {}; }

    /** Call at the start of every grid period. True when a new fade has just begun. */
    bool beginGrid()
    {
        if (fade.active)
        {
            fade.start += fade.step * gridSize;

            if (fade.start < 1.0f - fade.step)
            {
                fade.step = std::min (fade.step, (1.0f - fade.start) / gridSize);
                return false;
            }

            now = next;
            fade = {};
        }

        if (wanted == now)
            return false;

        next = wanted;
        fade = { true, 0.0f, stepPerSample };
        return true;
    }

    /** The set in use, or the one being faded to. */
    const Lengths& latest() const       { return fade.active ? next : now; }

    Lengths now {}, next {};
    LengthFade fade;

private:
    Lengths wanted {};
    float stepPerSample = 1;
};

/** Clears a few thousand samples per call, so that a device can empty megabytes of delay
    memory without missing a deadline. */
class GradualClear
{
public:
    void start()            { position = 0; }
    bool isDone() const     { return position == finished; }
    void finish()           { position = finished; }

    template <typename Lines>
    void step (Lines&& forEachLine)
    {
        constexpr std::size_t amount = 256;
        bool anyLeft = false;
        forEachLine ([&] (SincDelayLine& line)
        {
            line.clearRange (position, amount);
            anyLeft = anyLeft || position + amount < line.storageSize();
        });
        position = anyLeft ? position + amount : finished;
    }

private:
    static constexpr std::size_t finished = ~(std::size_t) 0;
    std::size_t position = finished;
};
}
