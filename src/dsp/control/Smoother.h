#pragma once

#include "dsp/core/Math.h"

namespace spritz::dsp
{
/** Moves to each new target in a straight line over a fixed time. Use it for gains. */
class LinearSmoother
{
public:
    void prepare (double sampleRate, double seconds)
    {
        rampLength = std::max (1, (int) std::lround (sampleRate * seconds));
        snap (target);
    }

    void snap (float value)     { current = target = value; remaining = 0; }

    void setTarget (float value)
    {
        if (value == target)
            return;

        target = value;
        remaining = rampLength;
        step = (target - current) / (float) rampLength;
    }

    float next()
    {
        if (remaining == 0)
            return target;

        current = --remaining == 0 ? target : current + step;
        return current;
    }

    /** Writes the next numSamples values. */
    void fill (float* output, int numSamples)
    {
        int n = 0;

        for (; n < numSamples && remaining > 0; ++n)
            output[n] = next();

        std::fill (output + n, output + numSamples, target);
    }

    bool isMoving() const       { return remaining > 0; }
    float targetValue() const   { return target; }

private:
    float current = 0, target = 0, step = 0;
    int remaining = 0, rampLength = 1;
};

/** Approaches the target exponentially in log2, so equal times cover equal musical
    intervals. Use it for frequencies. Values must be positive. */
class FrequencySmoother
{
public:
    void prepare (double sampleRate, double seconds)
    {
        coefficient = (float) onePoleCoefficient (seconds, sampleRate);
        current = target;
    }

    void snap (float hz)        { setTarget (hz); current = target; }
    void setTarget (float hz)   { targetHz = hz; target = std::log2 (hz); }

    float next()
    {
        current += (target - current) * coefficient;

        if (std::abs (target - current) < 1.0e-5f)
            current = target;

        return current == target ? targetHz : std::exp2 (current);
    }

    bool isMoving() const       { return current != target; }
    float targetValue() const   { return targetHz; }

private:
    float current = 10, target = 10, targetHz = 1024, coefficient = 1;
};

/** Approaches the target without a corner in its path, even when the target changes on the
    way: two equal one-poles in a row. Use it for decibels, or any value where a sudden
    change of slope is audible. Covers 90% of a step in about four time constants. */
class SoftSmoother
{
public:
    void prepare (double sampleRate, double timeConstant)
    {
        coefficient = onePoleCoefficient (timeConstant, sampleRate);
        snap (target);
    }

    void snap (double value)        { first = second = target = value; }
    void setTarget (double value)   { target = value; }

    double next()
    {
        first += (target - first) * coefficient;
        second += (first - second) * coefficient;

        if (std::abs (target - first) + std::abs (first - second) < 1.0e-5)
            first = second = target;

        return second;
    }

    bool isMoving() const           { return second != target; }
    double targetValue() const      { return target; }

private:
    double first = 0, second = 0, target = 0, coefficient = 1;
};
}
