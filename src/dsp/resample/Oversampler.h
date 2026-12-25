#pragma once

#include "dsp/resample/Halfband.h"

namespace spritz::dsp
{
/** Runs a stereo process at a multiple of the sample rate, so that harmonics it creates
    above the original Nyquist frequency are filtered out instead of folding back as aliases.

        Oversampler oversampler;
        oversampler.prepare ({ .factor = 4, .sampleRate = rate, .maxBlockSize = size });
        ...
        auto high = oversampler.up (left, right, numSamples);
        shape (high.left, high.right, high.numSamples);     // edit in place
        oversampler.down (left, right, numSamples);

    A signal comes out unchanged up to 20 kHz (or 0.417 of the rate, above 48 kHz), delayed by
    latencySamples(), which is always whole. Images and aliases are at least 95 dB down there.

    Calls to up() and down() must alternate, with the same numSamples. */
class Oversampler
{
public:
    enum class Filter
    {
        lowLatency,         // Elliptic all-pass. 3 to 5 samples of latency, phase shift near 20 kHz.
        linearPhase         // FIR. 45 to 91 samples of latency. Use it to mix with an unfiltered signal.
    };

    struct Options
    {
        int factor = 4;                 // 1, 2, 4, 8 or 16
        Filter filter = Filter::lowLatency;
        double sampleRate = 48000;
        int maxBlockSize = 512;
        int innerDelay = 0;             // delay of the process itself, in oversampled samples.
                                        // It is counted in latencySamples() and rounded with the rest.
    };

    struct Buffer
    {
        float* left;
        float* right;
        int numSamples;
    };

    /** Allocates. */
    void prepare (const Options&);
    void reset();

    Buffer up (const float* left, const float* right, int numSamples);
    void down (float* left, float* right, int numSamples);

    int factor() const                  { return options.factor; }
    int latencySamples() const          { return latency; }

private:
    /** Tops the delay of the filters up to a whole number of low-rate samples. */
    class Padding
    {
    public:
        void prepare (double samples);
        void reset();
        void process (float* const* channels, int numSamples);

    private:
        std::array<std::vector<float>, 2> ring;
        std::size_t position = 0;
        bool isFractional = false;
        float coefficient = 0;
        std::array<float, 2> previousIn {}, previousOut {};
    };

    struct Level
    {
        std::array<std::vector<float>, 2> samples;
        HalfbandFir fir;
        HalfbandIir iir;
    };

    Options options;
    std::vector<Level> levels;          // levels[i] runs at 2^(i+1) times the sample rate
    std::array<std::vector<float>, 2> unprocessed;      // used when the factor is 1
    Padding padding;
    int latency = 0;
};
}
