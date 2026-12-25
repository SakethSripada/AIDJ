#pragma once

#include "EqCurve.h"
#include "dsp/spectral/MatrixConvolver.h"
#include <vector>

namespace spritz::dsp::eq
{
/** Applies the bands' magnitudes with no phase shift, by convolution.

    A new kernel is worked out in small steps on the audio thread. That keeps the cost of a
    change below a few percent of the time available, needs no second thread, and makes
    every render of the same automation identical. A changed knob is heard after about 50 ms
    and crossfades in. */
class LinearPhaseEq
{
public:
    /** Allocates. The kernel length must be a power of two. */
    void prepare (double sampleRate, int kernelLength);

    /** Clears the audio and brings the kernel fully up to date. */
    void reset (std::span<const BandSettings, numBands>, double gainScale);

    /** Call once per tick: notes changes and does one step of any work they caused. */
    void update (std::span<const BandSettings, numBands>, double gainScale);

    void process (float* left, float* right, int numSamples)    { convolver.process (left, right, numSamples); }

    int latencySamples() const                      { return length / 2 + convolver.partitionSize(); }

private:
    /** What a band adds to the kernel, compared to notice changes. */
    struct Target
    {
        bool on = false;
        BandType type = BandType::bell;
        ChannelMode channel = ChannelMode::stereo;
        int slope = 0;
        double hz = 0, gainDb = 0, q = 0;

        bool operator== (const Target&) const = default;
    };

    enum class Stage { idle, bands, combine, transform, partition, ready };

    double sampleRate = 48000;
    int length = 0, numBins = 0;
    MatrixConvolver convolver;
    std::unique_ptr<Fft> fft;

    std::array<Target, numBands> wanted, built;
    std::array<std::vector<float>, numBands> gains;             // per bin, for each band
    std::array<AlignedVector, 4> paths;                         // spectrum, then impulse response
    AlignedVector rotated, window;

    Stage stage = Stage::idle;
    int band = 0, position = 0, path = 0;
    BandCurve curve;
    bool hasCrossPaths = false;

    void setWanted (std::span<const BandSettings, numBands>, double gainScale);
    void step();
    void stepBands();
    void stepCombine();
    void stepTransform();
    void stepPartition();
    void combine (int bin);
};
}
