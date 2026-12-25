#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace spritz::dsp
{
/** Stereo loudness to ITU-R BS.1770 and EBU Tech 3341 and 3342. Values are in LUFS, or LU
    for the range, and may be read from any thread. */
class LoudnessMeter
{
public:
    static constexpr float silence = -100.0f;

    void prepare (double sampleRate);
    void reset();

    /** Starts a new integrated measurement and leaves the others running. */
    void restartIntegration();

    /** Returns true if the values below have changed. */
    bool process (const float* left, const float* right, int numSamples);

    /** The values below change every 100 ms. This many more samples complete the next step. */
    int samplesUntilUpdate() const  { return stepLength - stepPosition; }

    float momentary() const         { return momentaryLoudness.load (std::memory_order_relaxed); }      // last 400 ms
    float shortTerm() const         { return shortTermLoudness.load (std::memory_order_relaxed); }      // last 3 s
    float integrated() const        { return integratedLoudness.load (std::memory_order_relaxed); }     // gated, since the start
    float range() const             { return loudnessRange.load (std::memory_order_relaxed); }

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    };

    /** Counts blocks by loudness, so a measurement of any length takes the same memory. */
    class Histogram
    {
    public:
        void reset();
        void add (double energy);

        /** The loudness of all blocks above the absolute gate, and optionally a gate relative to that. */
        double gatedLoudness (double relativeGate) const;
        double percentileRange (double relativeGate, double low, double high) const;

    private:
        static constexpr int size = 1200;               // 0.1 LU steps from the absolute gate at -70 LUFS
        static constexpr double absoluteGate = -70.0, step = 0.1;

        double meanAbove (int firstBin) const;
        int firstBinAbove (double loudness) const;

        std::array<double, size> energies {};
        std::array<std::uint32_t, size> counts {};
    };

    void finishStep();

    static constexpr int stepsPerSecond = 10, momentarySteps = 4, shortTermSteps = 30;

    Biquad shelf, highPass;
    std::array<std::array<double, 4>, 2> states {};     // per channel, two for each filter
    std::array<double, shortTermSteps> steps {};        // mean energy of each 100 ms
    int stepLength = 4800, stepPosition = 0, stepIndex = 0, stepsSinceStart = 0;
    double stepEnergy = 0;
    Histogram momentaryBlocks, shortTermBlocks;
    std::atomic<float> momentaryLoudness { silence }, shortTermLoudness { silence },
                       integratedLoudness { silence }, loudnessRange { 0 };
};
}
