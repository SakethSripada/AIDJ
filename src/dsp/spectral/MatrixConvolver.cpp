#include "MatrixConvolver.h"
#include <algorithm>

namespace spritz::dsp
{
namespace
{
constexpr int numPaths = 4;
constexpr std::array<int, numPaths> sourceOf { 0, 1, 1, 0 };
}

void MatrixConvolver::prepare (int partitionSize, int numPartitions)
{
    size = partitionSize;
    partitions = numPartitions;
    fft = std::make_unique<Fft> (2 * size);
    const auto block = (std::size_t) (2 * size), all = block * (std::size_t) partitions;

    for (auto& kernel : kernels)
        for (auto& spectra : kernel.spectra)
            spectra.assign (all, 0.0f);

    for (std::size_t channel = 0; channel < 2; ++channel)
    {
        input[channel].assign (block, 0.0f);
        history[channel].assign (all, 0.0f);
        output[channel].assign (block, 0.0f);
        fadeOutput[channel].assign (block, 0.0f);
    }

    sum.assign (block, 0.0f);
    taps.assign (block, 0.0f);
    reset();
}

void MatrixConvolver::reset()
{
    for (auto* buffers : { &input, &history, &output })
        for (auto& buffer : *buffers)
            std::fill (buffer.begin(), buffer.end(), 0.0f);

    position = 0;
    newest = 0;
    fadePending = false;
}

void MatrixConvolver::loadPartition (int path, int partition, const float* source)
{
    std::copy_n (source, size, taps.begin());
    std::fill (taps.begin() + size, taps.end(), 0.0f);
    auto& spectra = kernels[(std::size_t) (1 - current)].spectra[(std::size_t) path];
    fft->forwardUnordered (taps.data(), spectra.data() + 2 * size * partition);
}

void MatrixConvolver::copyPartition (int fromPath, int toPath, int partition)
{
    auto& spectra = kernels[(std::size_t) (1 - current)].spectra;
    const int block = 2 * size;
    std::copy_n (spectra[(std::size_t) fromPath].begin() + block * partition, block,
                 spectra[(std::size_t) toPath].begin() + block * partition);
}

void MatrixConvolver::fadeToLoaded (bool hasCrossPaths)
{
    kernels[(std::size_t) (1 - current)].hasCrossPaths = hasCrossPaths;
    fadePending = true;
}

void MatrixConvolver::switchToLoaded (bool hasCrossPaths)
{
    kernels[(std::size_t) (1 - current)].hasCrossPaths = hasCrossPaths;
    current = 1 - current;
    fadePending = false;
}

void MatrixConvolver::process (float* left, float* right, int numSamples)
{
    const std::array<float*, 2> audio { left, right };

    for (int done = 0; done < numSamples;)
    {
        const int n = std::min (numSamples - done, size - position);

        // The input's second half collects the new partition while the output's second half,
        // the valid part of an overlap-save block, plays the previous one.
        for (std::size_t channel = 0; channel < 2; ++channel)
        {
            float* samples = audio[channel] + done;
            std::copy_n (samples, n, input[channel].begin() + size + position);
            std::copy_n (output[channel].begin() + size + position, n, samples);
        }

        position += n;
        done += n;

        if (position == size)
        {
            processPartition();
            position = 0;
        }
    }
}

void MatrixConvolver::processPartition()
{
    newest = (newest + partitions - 1) % partitions;

    for (std::size_t channel = 0; channel < 2; ++channel)
    {
        fft->forwardUnordered (input[channel].data(), history[channel].data() + 2 * size * newest);
        std::copy_n (input[channel].begin() + size, size, input[channel].begin());
    }

    convolve (kernels[(std::size_t) current], output);

    if (! fadePending)
        return;

    current = 1 - current;
    fadePending = false;
    convolve (kernels[(std::size_t) current], fadeOutput);

    for (std::size_t channel = 0; channel < 2; ++channel)
        for (int i = 0; i < size; ++i)
        {
            float& out = output[channel][(std::size_t) (size + i)];
            out += (fadeOutput[channel][(std::size_t) (size + i)] - out) * ((float) (i + 1) / (float) size);
        }
}

void MatrixConvolver::convolve (const Kernel& kernel, std::array<AlignedVector, 2>& destination)
{
    for (int channel = 0; channel < 2; ++channel)
    {
        std::fill (sum.begin(), sum.end(), 0.0f);

        for (int path = channel; path < (kernel.hasCrossPaths ? numPaths : 2); path += 2)
        {
            const auto& source = history[(std::size_t) sourceOf[(std::size_t) path]];
            const auto& spectra = kernel.spectra[(std::size_t) path];

            for (int p = 0; p < partitions; ++p)
                fft->multiplyAdd (source.data() + 2 * size * ((newest + p) % partitions),
                                  spectra.data() + 2 * size * p, sum.data());
        }

        fft->inverseUnordered (sum.data(), destination[(std::size_t) channel].data());
    }
}
}
