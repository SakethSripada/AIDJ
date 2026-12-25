#pragma once

#include "dsp/control/Smoother.h"
#include "dsp/delay/SincDelayLine.h"
#include <array>

namespace spritz::dsp
{
/** Two all-pass filters in series that smear a sound without changing its tone. The amount
    sets how far apart their reflections are, so small amounts blur an attack and large ones
    turn it into a cloud. Lies inside a feedback loop, so every repeat is smeared further. */
class LoopDiffuser
{
public:
    void prepare (double rate, std::array<double, 2> longestSeconds)
    {
        sampleRate = rate;
        sizeCoefficient = onePoleCoefficient (0.1, rate);
        enabled.prepare (rate, 0.02);

        for (std::size_t i = 0; i < stages.size(); ++i)
        {
            stages[i].longest = longestSeconds[i] * rate;
            stages[i].line.prepare ((int) stages[i].longest + 16);
        }

        reset();
    }

    void reset()
    {
        for (auto& s : stages)
            s.line.reset();

        size = targetSize;
        enabled.snap (enabled.targetValue());
    }

    /** 0 to 1; zero takes the filters out of the path. */
    void setAmount (float amount)
    {
        enabled.setTarget (amount > 0.0f ? 1.0f : 0.0f);

        if (amount > 0.0f)
            targetSize = 0.05 + 0.95 * amount;
    }

    float process (float x)
    {
        const float wet = enabled.next();
        size += (targetSize - size) * sizeCoefficient;

        if (wet == 0.0f)
        {
            // This is what the filters would hold with no feedback. The feedback rises with
            // the wet level, so they start without a step when switched on.
            for (auto& s : stages)
                s.line.push (x);

            return x;
        }

        const float g = 0.6f * wet;
        float y = x;

        for (auto& s : stages)
        {
            const float delayed = s.line.read (std::max (SincDelayLine::minInterpolatedDelay, s.longest * size - 1.0));
            const float fed = y - g * delayed;
            s.line.push (fed);
            y += wet * (delayed + g * fed - y);
        }

        return y;
    }

private:
    struct Stage
    {
        SincDelayLine line;
        double longest = 0;
    };

    std::array<Stage, 2> stages;
    LinearSmoother enabled;
    double sampleRate = 48000, size = 1, targetSize = 1, sizeCoefficient = 1;
};
}
