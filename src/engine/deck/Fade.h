#pragma once

#include "engine/CompiledPlan.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace spritz::engine
{
/** A gain on its way to 0 or 1. Two of them that go opposite ways at the same time keep the power, or
    for sounds that are the same, the level. */
class Fade
{
public:
    enum class Shape : std::uint8_t { equalPower, equalGain };
    using Gains = std::array<float, quantum>;

    void set (bool isOn)                                { position = target = isOn ? 1.0f : 0.0f; delay = 0; }

    /** From wherever it is, `wait` frames from the start of this quantum. */
    void start (bool on, float frames, int wait = 0, Shape s = Shape::equalPower)
    {
        // The other shape at the same level.
        if (s != shape)
            position = s == Shape::equalGain ? std::sin (position * halfPi) : std::asin (std::min (1.0f, position)) / halfPi;

        shape = s;
        target = on ? 1.0f : 0.0f;
        step = 1.0f / std::max (1.0f, frames);
        delay = std::clamp (wait, 0, quantum);
    }

    bool isOff() const                                  { return position == 0 && target == 0; }
    bool isOn() const                                   { return position == 1 && target == 1; }
    bool isLeaving() const                              { return target == 0; }
    float level() const                                 { return position; }

    /** The next quantum. */
    void fill (Gains& gains)
    {
        for (int i = 0; i < quantum; ++i)
        {
            if (i >= delay && position != target)
                position = target > position ? std::min (target, position + step) : std::max (target, position - step);

            gains[(std::size_t) i] = shape == Shape::equalGain || position == 0 || position == 1 ? position : std::sin (position * halfPi);
        }

        delay = 0;
    }

private:
    static constexpr float halfPi = 1.57079632679f;

    float position = 0, target = 0, step = 1;
    int delay = 0;
    Shape shape = Shape::equalPower;
};
}
