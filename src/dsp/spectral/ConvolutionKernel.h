#pragma once

#include "dsp/spectral/Fft.h"
#include <array>
#include <span>

namespace spritz::dsp
{
/** How StagedConvolver cuts a response into pieces. The first taps are applied directly, which
    is what makes the output immediate. The rest is transformed in partitions that get longer
    further into the response. Only the first stage has to be ready at once: the others begin
    two of their partitions into the response, so their work can be spread over a whole one.

    The sizes were chosen by measuring. Partitions of 4096 at the end would be a fifth cheaper
    for 4 seconds, but one of their transforms takes three times as long as the mean block of a
    short response, against less than twice with these. */
struct ConvolutionLayout
{
    struct Stage
    {
        int size, start;                                // of a partition; the first tap it covers

        int timeToSpare() const                         { return start - size; }
    };

    static constexpr int numHeadTaps = 64;
    static constexpr std::array<Stage, 3> stages { { { 64, 64 }, { 256, 512 }, { 2048, 4096 } } };

    /** Partitions of a stage for a response of this many taps. */
    static int numPartitions (std::size_t stage, int numTaps)
    {
        const int end = stage + 1 < stages.size() ? std::min (numTaps, stages[stage + 1].start) : numTaps;
        return std::max (0, end - stages[stage].start + stages[stage].size - 1) / stages[stage].size;
    }
};

/** A stereo impulse response made ready for StagedConvolver. Making one allocates and takes a
    while, so do it on a worker or the message thread. It never changes afterward. */
class ConvolutionKernel
{
public:
    enum Path { leftToLeft, rightToRight, rightToLeft, leftToRight, numPaths };

    /** One response for each channel. The channels don't mix. */
    ConvolutionKernel (std::span<const float> left, std::span<const float> right);

    /** True stereo: how each side of the input reaches each side of the output. */
    explicit ConvolutionKernel (const std::array<std::span<const float>, numPaths>& responses);

    int numTaps() const                                 { return length; }
    int numPartitions (std::size_t stage) const         { return ConvolutionLayout::numPartitions (stage, length); }
    bool hasCrossPaths() const                          { return hasCross; }

    /** The first taps in reverse order. */
    const float* head (std::size_t path) const          { return heads[path].data(); }

    const float* spectrum (std::size_t stage, std::size_t path, int partition) const
    {
        return spectra[stage][path].data() + 2 * ConvolutionLayout::stages[stage].size * partition;
    }

private:
    static constexpr std::size_t numStages = ConvolutionLayout::stages.size();

    std::array<AlignedVector, numPaths> heads;
    std::array<std::array<AlignedVector, numPaths>, numStages> spectra;
    int length = 0;
    bool hasCross = false;
};
}
