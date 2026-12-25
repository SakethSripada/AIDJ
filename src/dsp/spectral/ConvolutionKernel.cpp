#include "ConvolutionKernel.h"
#include <algorithm>

namespace spritz::dsp
{
ConvolutionKernel::ConvolutionKernel (std::span<const float> left, std::span<const float> right)
    : ConvolutionKernel (std::array<std::span<const float>, numPaths> { left, right, {}, {} })
{
}

ConvolutionKernel::ConvolutionKernel (const std::array<std::span<const float>, numPaths>& responses)
{
    for (const auto& r : responses)
        length = std::max (length, (int) r.size());

    hasCross = ! responses[rightToLeft].empty() || ! responses[leftToRight].empty();

    // Copies what there is of a stretch of a response, with zeros after its end.
    const auto copy = [] (std::span<const float> from, int start, int count, float* to)
    {
        const int available = std::clamp ((int) from.size() - start, 0, count);
        std::copy_n (from.data() + (available > 0 ? start : 0), available, to);
        std::fill (to + available, to + count, 0.0f);
    };

    for (std::size_t path = 0; path < (std::size_t) (hasCross ? numPaths : 2); ++path)
    {
        heads[path].resize (ConvolutionLayout::numHeadTaps);
        copy (responses[path], 0, ConvolutionLayout::numHeadTaps, heads[path].data());
        std::reverse (heads[path].begin(), heads[path].end());
    }

    for (std::size_t s = 0; s < numStages; ++s)
    {
        const auto [size, start] = ConvolutionLayout::stages[s];
        const int partitions = numPartitions (s);

        if (partitions == 0)
            break;

        Fft fft (2 * size);
        AlignedVector taps ((std::size_t) (2 * size));

        for (std::size_t path = 0; path < (std::size_t) (hasCross ? numPaths : 2); ++path)
        {
            spectra[s][path].resize ((std::size_t) (2 * size * partitions));

            for (int p = 0; p < partitions; ++p)
            {
                copy (responses[path], start + p * size, size, taps.data());
                fft.forwardUnordered (taps.data(), spectra[s][path].data() + 2 * size * p);
            }
        }
    }
}
}
