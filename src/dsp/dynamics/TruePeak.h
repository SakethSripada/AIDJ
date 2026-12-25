#pragma once

#include "dsp/control/Meter.h"
#include "dsp/core/Simd.h"
#include <array>

namespace spritz::dsp
{
/** Estimates the peak of the continuous waveform between samples. It interpolates at eight
    points per sample with 64-tap filters and fits a parabola around the highest, without which
    a 20 kHz tone at 44.1 kHz can read 0.14 dB low. */
class TruePeakDetector
{
public:
    static constexpr int latency = 32;

    TruePeakDetector()          { reset(); }
    void reset();

    /** Returns the largest magnitude from the sample `latency` ago up to, but not including,
        the next. A result known to be below `floor` may come back as zero, which is much
        cheaper: quiet passages skip the interpolation. */
    float next (float x, float floor = 0)
    {
        history[position] = history[position + length] = x;
        position = (position + 1) % length;

        // Three cells always cover the filter's window.
        cells[0] = std::max (cells[0], std::abs (x));
        const float loudest = std::max (cells[0], std::max (cells[1], cells[2]));

        if (position % cellLength == 0)
        {
            cells[2] = cells[1];
            cells[1] = cells[0];
            cells[0] = 0;
        }

        if (loudest * largestGain() < floor || loudest == 0.0f)
        {
            lastPoint = 0;
            return 0;
        }

        return interpolate (floor);
    }

    /** The sample that the last result of next() starts from. */
    float delayed() const       { return history[position + length - 1 - latency]; }

private:
    static constexpr std::size_t length = 64, phases = 8, cellLength = 32;
    using Table = std::array<std::array<float, phases>, length>;

    static const Table& table();
    static float largestGain();
    float interpolate (float floor);

    alignas (16) std::array<float, length * 2> history;     // written twice so that the window is contiguous
    std::array<float, 3> cells;
    float lastPoint;                                        // the highest-phase value of the last call
    std::size_t position;
};

/** A stereo true-peak meter. Interpolates only where the reading could rise. */
class TruePeakMeter
{
public:
    void prepare (double sampleRate)
    {
        meter.prepare (sampleRate, 1.0);
        reset();
    }

    void reset()
    {
        meter.reset();
        for (auto& d : detectors)
            d.reset();
    }

    void process (const float* left, const float* right, int numSamples)
    {
        float peak = meter.value() * 0.9f;

        for (int n = 0; n < numSamples; ++n)
            peak = std::max ({ peak, detectors[0].next (left[n], peak), detectors[1].next (right[n], peak) });

        meter.update (peak > meter.value() * 0.9f ? peak : 0.0f, numSamples);
    }

    /** As a gain, falling back slowly after each peak. */
    float value() const         { return meter.value(); }

private:
    std::array<TruePeakDetector, 2> detectors;
    PeakMeter meter;
};
}
