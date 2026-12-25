#pragma once

#include "dsp/spectral/MinimumPhaseFilter.h"
#include <vector>

namespace spritz::dsp
{
/** Turns down whatever sticks out of the spectrum around it: rings, whistles and harsh notes.
    It compares each narrow band with the octave around it, so it acts the same however loud
    the audio is. There is no delay, and attacks pass before it reacts. Both channels get the
    same reduction, which leaves the stereo image alone.

    Lows are measured over a longer time than highs, because low notes lie closer together. */
class SpectralGain
{
public:
    struct Settings
    {
        float depth = 1;                                // dB of reduction for each dB too many
        float selectivityDb = 3;                        // how far a band may stick out
        float maxCutDb = 18;
        double attackSeconds = 0.005;                   // each at least a few periods of the band
        double releaseSeconds = 0.06;
    };

    /** Allocates. The bandwidth is that of the narrow bands, in octaves. */
    void prepare (double sampleRate, double bandwidth = 1.0 / 12);
    void reset();
    void setSettings (const Settings&);

    /** Scales the reduction by a function of the frequency in Hz, from 0 to 1. */
    template <typename Function>
    void setWeights (Function&& weightAt)
    {
        for (auto& point : points)
            point.weight = weightAt (point.hz);
    }

    void process (float* left, float* right, int numSamples);

    /** For displays: the present reduction in dB, not negative, at a frequency. */
    float reductionAt (double hz) const;

private:
    /** The power spectrum of the last `size` samples, and how far each band sticks out of it. */
    struct Detector
    {
        struct Range
        {
            int first, last;                            // bins, the last one excluded
        };

        void prepare (int size, int numBins, double bandwidth);
        void measure (std::size_t channel, const float* audio);
        void sumPower();
        float excessDb (int bin) const;

        std::unique_ptr<Fft> fft;
        AlignedVector window, frame;
        std::array<AlignedVector, 2> spectra;
        std::vector<double> sums;                       // of the power in all lower bins
        std::vector<Range> narrow, wide;
    };

    /** A frequency at which the reduction is worked out. In between it is interpolated. */
    struct Point
    {
        double hz;
        int bin;                                        // of the longer detector
        float shortShare;                               // how much the shorter one counts
        float weight, attack, release, reduction;
    };

    static constexpr int numSteps = 8;                  // that the work for a hop is spread over
    static constexpr int binRatio = 4;                  // between the detectors

    void work (int step);
    void updateReductions();
    void updateCurve();

    double rate = 48000;
    int hop = 0, longSize = 0, position = 0;
    Settings settings;
    Detector longDetector, shortDetector;
    std::array<AlignedVector, 2> history;               // the past, then the present hop
    std::vector<Point> points;
    MinimumPhaseFilter filter;
};
}
