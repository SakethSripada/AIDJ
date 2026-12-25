#pragma once

#include "dsp/spectral/Fft.h"
#include <array>
#include <memory>
#include <span>

namespace spritz::dsp
{
/** Convolves stereo audio with a 2x2 matrix of long impulse responses, in equal partitions
    in the frequency domain, and crossfades when the responses are replaced.

    The output is one partition late. */
class MatrixConvolver
{
public:
    /** The spectra of every partition for each path, as leftToLeft, rightToRight, rightToLeft, leftToRight. */
    struct Kernel
    {
        std::array<AlignedVector, 4> spectra;
        bool hasCrossPaths = false;
    };

    /** Allocates. The partition size must be a power of two, at least 16. */
    void prepare (int partitionSize, int numPartitions);

    /** Forgets past audio and drops any fade in progress. */
    void reset();

    int partitionSize() const                       { return size; }
    int numPartitions() const                       { return partitions; }

    /** Transforms one partition of a response into the kernel that isn't in use. */
    void loadPartition (int path, int partition, const float* taps);

    /** Gives a path the same partition as another that was just loaded, for the price of a copy. */
    void copyPartition (int fromPath, int toPath, int partition);

    /** Switches to the loaded kernel over one partition, starting with the next one. */
    void fadeToLoaded (bool hasCrossPaths);

    /** The same, at once. Use it with reset(). */
    void switchToLoaded (bool hasCrossPaths);

    bool isFading() const                           { return fadePending; }

    void process (float* left, float* right, int numSamples);

private:
    int size = 0, partitions = 0, position = 0, newest = 0, current = 0;
    bool fadePending = false;
    std::unique_ptr<Fft> fft;
    std::array<Kernel, 2> kernels;
    std::array<AlignedVector, 2> input, history, output, fadeOutput;
    AlignedVector sum, taps;

    void processPartition();
    void convolve (const Kernel&, std::array<AlignedVector, 2>& destination);
};
}
