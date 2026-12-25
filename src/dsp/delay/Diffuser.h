#pragma once

#include "dsp/delay/LaneBlock.h"
#include "dsp/delay/ReverbDecay.h"

namespace spritz::dsp
{
/** Turns one click into thousands of echoes before it reaches the reverb's feedback loop.

    Each of four steps delays the 16 lanes by different amounts, flips some of them and mixes
    all of them together, which multiplies the number of echoes by 16. The mixing matrix is
    built from rotations: at full strength it is a Hadamard matrix, at zero it leaves the
    lanes separate, and in between it still neither adds nor loses energy. */
class Diffuser
{
public:
    static constexpr std::size_t numSteps = 4;
    using Lengths = std::array<LaneLengths, numSteps>;

    /** `longest` is the longest delay of each step in samples. */
    void prepare (const std::array<int, numSteps>& longest);
    /** Settles all moving values. Clearing the lines is the owner's job, see forEachLine(). */
    void restart();

    /** 0 to 1. */
    void setAmount (float amount);

    void setLosses (const DecayTimes&, const Lengths&, double sampleRate);

    void glide (float coefficient);
    void process (LaneBlock&, GridSpan, const Lengths& now, const Lengths& next, const LengthFade&);

    template <typename Function>
    void forEachLine (Function&& function)
    {
        for (auto& step : lines)
            for (auto& line : step)
                function (line);
    }

private:
    void updateMix();

    std::array<std::array<SincDelayLine, numLanes>, numSteps> lines;
    std::array<std::array<float, numLanes>, numSteps> gains {}, gainGoals {};
    float tangent = 0, mixGain = 1, angle = 0, angleGoal = 0;
};
}
