#pragma once

#include "dsp/control/RandomLfo.h"
#include "dsp/delay/LaneBlock.h"
#include "dsp/delay/ReverbDecay.h"

namespace spritz::dsp::reverb
{
/** The plate mode: the figure-of-eight loop and output taps of Jon Dattorro, "Effect Design,
    Part 1" (JAES 45(9), 1997), with two changes.

    The paper smears a mono input with four all-pass filters. Through its few taps that takes
    a third of a second to become dense, while a real plate is dense almost at once. Here each
    channel has eight, and they are heard directly as well as through the loop. They have to
    be all-passes: a diffuser that colors the sound would multiply the loop's resonances.

    Every delay loses sound in proportion to its length instead of there being one decay gain
    per half, so the decay time comes out as set. */
class PlateTail
{
public:
    void prepare (double sampleRate);
    /** Settles all moving values. Clearing the lines is the owner's job, see forEachLine(). */
    void restart();

    void setSize (double size);
    void setDecay (const DecayTimes&, bool frozen);
    void setDiffusion (float amount)                    { diffusionGoal = amount; }
    void setModulation (double hz, double depthSamples);

    void beginGrid (float glideCoefficient);
    void process (const float* left, const float* right, float* outLeft, float* outRight, GridSpan);

    template <typename Function>
    void forEachLine (Function&& function)
    {
        for (auto& half : halves)
        {
            for (auto& line : half.inputLines)
                function (line);

            for (auto& line : half.lines)
                function (line);
        }
    }

private:
    static constexpr std::size_t numInputs = 8, numTaps = 7;

    /** The order sound meets the four delays in each half of the loop. */
    enum Stage : std::size_t { wanderingAllPass, firstDelay, secondAllPass, secondDelay, numStages };

    struct Lengths
    {
        std::array<std::array<int, numInputs>, 2> input {};
        std::array<std::array<int, numStages>, 2> loop {};
        std::array<std::array<int, numTaps>, 2> taps {};
        bool operator== (const Lengths&) const = default;
    };

    struct Half
    {
        std::array<SincDelayLine, numInputs> inputLines;
        std::array<SincDelayLine, numStages> lines;
        std::array<float, numInputs> inputGains {}, inputGoals {};
        std::array<float, numStages> gains {}, gainGoals {};
        RandomLfo lfo;
        double extraStart = 0, extraStep = 0;
        float firstOutput = 0, secondOutput = 0;    // of the two plain delays, this sample
    };

    Lengths lengthsFor (double size) const;
    void updateDecay();
    float read (const SincDelayLine&, int now, int next, float weight) const;
    float allPass (SincDelayLine&, float delayed, float input, float coefficient) const;
    float smear (std::size_t index, float input, float weight);
    void readDelays (float weight);
    void feedHalf (std::size_t index, float input, int gridPosition, float weight);
    float tap (std::size_t side, std::size_t index, float weight) const;

    std::array<Half, 2> halves;
    DecayFilters<4> filters;         // after each plain delay of each half
    FadingLengths<Lengths> lengths;
    std::array<std::array<float, numTaps>, 2> tapGains {}, tapGoals {};
    DecayTimes decay;
    double sampleRate = 48000, depth = 0, depthGoal = 0;
    float cyclesPerGrid = 0, diffusion = 0.8f, diffusionGoal = 0.8f;
    bool isFrozen = false;
};
}
