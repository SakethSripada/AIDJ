#pragma once

#include "dsp/control/Smoother.h"

namespace spritz::dsp
{
/** A smoothed value for processors that recalculate their coefficients every few samples:
    a SoftSmoother that moves once per tick, with straight lines in between. */
class TickSmoother
{
public:
    void prepare (double sampleRate, int samplesPerTick, double timeConstant)
    {
        length = samplesPerTick;
        smoother.prepare (sampleRate / samplesPerTick, timeConstant);
        snap (smoother.targetValue());
    }

    void snap (double newValue)         { smoother.snap (newValue); current = newValue; step = 0; }

    /** Call at the start of a tick, then next() once for each of its samples. */
    void beginTick (double target)
    {
        smoother.setTarget (target);

        if (smoother.isMoving())
        {
            step = (smoother.next() - current) / length;
        }
        else
        {
            current = target;
            step = 0;
        }
    }

    double next()                       { return current += step; }
    double value() const                { return current; }
    bool isMoving() const               { return step != 0; }

private:
    SoftSmoother smoother;
    double current = 0, step = 0;
    int length = 1;
};
}
