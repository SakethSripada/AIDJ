#include "analysis/Analyzer.h"
#include "dsp/core/Denormals.h"
#define NOMINMAX    // r8brain includes windows.h
#include <CDSPResampler.h>
#include <algorithm>
#include <cmath>

namespace spritz::analysis
{
Audio resample (const Audio& source, double sampleRate)
{
    if (sampleRate == source.sampleRate || source.frames() == 0 || ! (sampleRate > 0) || ! (source.sampleRate > 0))
    {
        auto copy = source;
        if (sampleRate > 0) copy.sampleRate = sampleRate;
        return copy;
    }

    // The filter leaves everything up to 98 % of the highest frequency as it is, and has no delay: frame n is
    // the same moment as before, which cues and grids rely on.
    const dsp::ScopedNoDenormals noDenormals;
    constexpr int framesAtOnce = 4096;
    constexpr double transition = 2.0;          // percent
    r8b::CDSPResampler24 converter (source.sampleRate, sampleRate, framesAtOnce, transition);

    Audio result;
    result.sampleRate = sampleRate;
    const auto frames = (std::size_t) std::ceil ((double) source.frames() * sampleRate / source.sampleRate);

    for (std::size_t c = 0; c < 2; ++c)
    {
        const auto& in = source.channels[c];
        auto& out = result.channels[c];
        out.resize (frames);

        // Many tracks are mono in a stereo file.
        if (c == 1 && in == source.channels[0])
        {
            out = result.channels[0];
            break;
        }

        std::array<double, framesAtOnce> block {};
        std::size_t read = 0, written = 0;

        while (written < frames)
        {
            const auto count = std::min<std::size_t> (framesAtOnce, in.size() - read);
            std::copy_n (in.begin() + (std::ptrdiff_t) read, count, block.begin());
            std::fill (block.begin() + (std::ptrdiff_t) count, block.end(), 0.0);
            read += count;

            double* converted = nullptr;
            const auto ready = std::min ((std::size_t) converter.process (block.data(), framesAtOnce, converted), frames - written);
            for (std::size_t i = 0; i < ready; ++i) out[written + i] = (float) converted[i];
            written += ready;
        }

        converter.clear();
    }

    return result;
}
}
