#pragma once

#include <algorithm>

namespace spritz::engine
{
/** A value that moves to its target in a straight line, and the area below it: a rate, and the way
    that it covers. */
struct Ramp
{
    double value = 0, target = 0, framesLeft = 0;

    void jumpTo (double to)                             { *this = { to, to, 0 }; }

    void glideTo (double to, double frames)
    {
        if (frames < 1) { jumpTo (to); return; }
        target = to;
        framesLeft = frames;
    }

    bool isMoving() const                               { return framesLeft > 0; }

    double at (double frames) const
    {
        if (frames >= framesLeft) return target;
        return frames <= 0 ? value : value + (target - value) * (frames / framesLeft);
    }

    /** From now until so many frames later. Before now the value counts as constant. */
    double integral (double frames) const
    {
        if (frames <= 0) return value * frames;
        const double during = std::min (frames, framesLeft);
        return 0.5 * (value + at (during)) * during + target * (frames - during);
    }

    void advance (double frames)
    {
        value = at (frames);
        framesLeft = std::max (0.0, framesLeft - frames);
        if (framesLeft == 0) value = target;
    }
};
}
