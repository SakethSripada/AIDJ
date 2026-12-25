#pragma once

#include "engine/mixer/Mixer.h"
#include <algorithm>
#include <cmath>

/** What the parts of the mixer share: ramps over one quantum and sums of blocks. */
namespace spritz::engine::mix
{
using Ramp = ParamBlock::Ramp;

inline constexpr Ramp unity { 1, 1 };

/** Below -90 dB a tail is over. */
inline constexpr float inaudible = 3.0e-5f;

constexpr bool isSilent (Ramp r)                { return r.start == 0 && r.end == 0; }
constexpr bool isUnity (Ramp r)                 { return r.start == 1 && r.end == 1; }
constexpr Ramp operator* (Ramp a, Ramp b)       { return { a.start * b.start, a.end * b.end }; }
constexpr Ramp operator* (Ramp a, float b)      { return { a.start * b, a.end * b }; }

/** What to add for each frame. */
constexpr float stepOf (Ramp r)                 { return (r.end - r.start) * (1.0f / quantum); }

/** The value at a frame of the quantum. The last frame has the end value, where the next ramp begins. */
constexpr float at (Ramp r, int frame)          { return r.start + stepOf (r) * (float) (frame + 1); }

inline void clear (StereoBlock& block)
{
    for (auto& channel : block.channels)
        channel.fill (0);
}

inline void applyGain (StereoBlock& block, Ramp gain)
{
    if (isUnity (gain))
        return;

    for (auto& channel : block.channels)
        for (int n = 0; n < quantum; ++n)
            channel[(std::size_t) n] *= at (gain, n);
}

/** to += from * gain */
inline void add (StereoBlock& to, const StereoBlock& from, Ramp gain = unity)
{
    if (isSilent (gain))
        return;

    for (std::size_t c = 0; c < 2; ++c)
        for (int n = 0; n < quantum; ++n)
            to.channels[c][(std::size_t) n] += from.channels[c][(std::size_t) n] * at (gain, n);
}

inline float peakOf (const std::array<float, quantum>& channel)
{
    float peak = 0;
    for (float x : channel)
        peak = std::max (peak, std::abs (x));
    return peak;
}

inline float peakOf (const StereoBlock& block)  { return std::max (peakOf (block.channels[0]), peakOf (block.channels[1])); }

/** False if anything in it isn't a number that sound can have. */
inline bool isUsable (const StereoBlock& block)
{
    bool usable = true;
    for (auto& channel : block.channels)
        for (float x : channel)
            usable &= std::abs (x) < 1.0e6f;
    return usable;
}

inline float energyOf (const StereoBlock& block)
{
    float energy = 0;
    for (auto& channel : block.channels)
        for (float x : channel)
            energy += x * x;
    return energy;
}

/** A gain that a quantum moves toward its target by a fixed step, for what is switched. */
class Fade
{
public:
    void prepare (double sampleRate, double seconds)    { step = (float) (quantum / (seconds * sampleRate)); }
    void snap (float newValue)                          { value = newValue; }

    Ramp toward (float target)
    {
        const float before = value;
        value = target > value ? std::min (target, value + step) : std::max (target, value - step);
        return { before, value };
    }

    float now() const                                   { return value; }

private:
    float value = 0, step = 1;
};
}
