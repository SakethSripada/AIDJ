#include "NoteSpectrum.h"
#include "dsp/core/Math.h"
#include <cstdint>

namespace spritz::analysis
{
namespace
{
struct Kernel
{
    std::vector<float> re, im;
    std::int64_t half = 0;                      // samples before the middle one
};

Kernel makeKernel (double hz, double sampleRate, double cycles)
{
    const double length = cycles * sampleRate / hz;
    Kernel k;
    k.half = (std::int64_t) (length / 2);
    double sum = 0;

    for (auto n = -k.half; n <= k.half; ++n)
    {
        const double window = 0.5 + 0.5 * std::cos (dsp::twoPi * (double) n / length), phase = dsp::twoPi * hz / sampleRate * (double) n;
        k.re.push_back ((float) (window * std::cos (phase)));
        k.im.push_back ((float) (window * -std::sin (phase)));
        sum += window;
    }

    // The training data was scaled by the root of the length at 44.1 kHz.
    const auto scale = (float) (std::sqrt (cycles * 44100.0 / hz) / sum);
    for (auto& x : k.re) x *= scale;
    for (auto& x : k.im) x *= scale;
    return k;
}

/** The smallest copy of the sound that still has a tone well inside its range. */
int octaveFor (double hz, double sampleRate)
{
    int octave = dsp::SampleBuffer::numOctaves - 2;
    while (octave > 0 && hz * 2.5 >= sampleRate / (2 << octave)) --octave;
    return octave;
}
}

NoteSpectrum NoteSpectrum::of (const dsp::SampleBuffer& sound, double tuningCents)
{
    const double step = std::exp2 (1.0 / binsPerOctave), cycles = (step * step + 1) / (step * step - 1);
    NoteSpectrum result;
    result.frames = (std::size_t) ((double) sound.numFrames() / sound.sampleRate() * framesPerSecond) + 1;
    result.values.resize (numBins * result.frames);
    std::vector<float> mono;
    int current = -1;

    for (int bin = numBins; bin-- > 0;)
    {
        const double hz = lowestHz * std::exp2 ((double) bin / binsPerOctave + tuningCents / 1200);
        const int octave = octaveFor (hz, sound.sampleRate());
        const double sampleRate = sound.sampleRate() / (1 << octave);
        const auto kernel = makeKernel (hz, sampleRate, cycles);
        const auto count = (std::int64_t) kernel.re.size();

        if (octave != current)
        {
            current = octave;
            mono.resize ((std::size_t) sound.numFrames (octave));
            const float *left = sound.channel (0, octave), *right = sound.channel (1, octave);
            for (std::size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (left[i] + right[i]);
        }

        for (std::size_t f = 0; f < result.frames; ++f)
        {
            const std::int64_t first = std::llround ((double) f / framesPerSecond * sampleRate) - kernel.half;
            const auto from = std::max<std::int64_t> (0, -first), length = std::min (count, (std::int64_t) mono.size() - first) - from;
            if (length <= 0) continue;
            const float *x = mono.data() + (first + from), *re = kernel.re.data() + from, *im = kernel.im.data() + from;

            // Sums side by side, which compilers can turn into vectors.
            constexpr std::int64_t lanes = 8;
            float res[lanes] {}, ims[lanes] {};
            std::int64_t i = 0;
            for (; i + lanes <= length; i += lanes)
                for (std::int64_t k = 0; k < lanes; ++k) { res[k] += x[i + k] * re[i + k]; ims[k] += x[i + k] * im[i + k]; }
            for (; i < length; ++i) { res[0] += x[i] * re[i]; ims[0] += x[i] * im[i]; }

            float real = 0, imaginary = 0;
            for (std::int64_t k = 0; k < lanes; ++k) { real += res[k]; imaginary += ims[k]; }
            result.values[(std::size_t) bin * result.frames + f] = std::log1p (std::sqrt (real * real + imaginary * imaginary));
        }
    }

    return result;
}
}
