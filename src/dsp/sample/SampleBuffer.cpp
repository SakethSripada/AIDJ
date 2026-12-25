#include "SampleBuffer.h"
#include "dsp/core/Math.h"
#include "dsp/resample/HalfbandDesign.h"

namespace spritz::dsp
{
namespace
{
/** One side of a linear-phase halfband low-pass that passes 0.225 of the rate and stops the
    mirrored band by 109 dB. Entry i is the tap at distance 2i + 1. */
std::vector<float> designSide()
{
    const auto taps = designHalfbandFir (0.225, 109);
    std::vector<float> side (taps.begin() + (std::ptrdiff_t) (taps.size() / 2), taps.end());

    for (float& tap : side)
        tap *= 0.5f;                                    // the two sides sum to a half, as does the center

    return side;
}

/** Frame n of the result lines up with frame 2n of the input. */
std::vector<float> halve (const std::vector<float>& padded)
{
    static const auto taps = designSide();
    const auto reach = 2 * (std::int64_t) taps.size() - 1;
    constexpr int padding = SampleBuffer::padding;
    const auto inputFrames = (std::int64_t) padded.size() - 2 * padding;
    const auto outputFrames = (inputFrames + 1) / 2;
    std::vector<float> result ((std::size_t) (outputFrames + 2 * padding));
    const float* in = padded.data() + padding;

    // The filter rings past both ends of the audio, so part of the padding is computed too.
    for (std::int64_t n = -padding / 2; n < outputFrames + padding / 2; ++n)
    {
        const auto at = [&] (std::int64_t i) { return i >= -padding && i < inputFrames + padding ? in[i] : 0.0f; };
        const auto center = 2 * n;
        float sum = 0.5f * at (center);

        if (center - reach >= -padding && center + reach < inputFrames + padding)
        {
            for (std::size_t i = 0; i < taps.size(); ++i)
            {
                const auto distance = 2 * (std::int64_t) i + 1;
                sum += taps[i] * (in[center - distance] + in[center + distance]);
            }
        }
        else
        {
            for (std::size_t i = 0; i < taps.size(); ++i)
            {
                const auto distance = 2 * (std::int64_t) i + 1;
                sum += taps[i] * (at (center - distance) + at (center + distance));
            }
        }

        result[(std::size_t) (n + padding)] = sum;
    }

    return result;
}
}

std::shared_ptr<const SampleBuffer> SampleBuffer::create (std::span<const float> left, std::span<const float> right,
                                                          double sampleRate)
{
    std::shared_ptr<SampleBuffer> buffer (new SampleBuffer());
    buffer->frames = (std::int64_t) left.size();
    buffer->rate = sampleRate;
    buffer->stereo = ! right.empty();
    buffer->octaves.resize ((std::size_t) numOctaves);

    for (std::size_t channel = 0; channel < (buffer->stereo ? 2u : 1u); ++channel)
    {
        const auto source = channel == 0 ? left : right;
        auto& data = buffer->octaves[0].channels[channel];
        data.resize (left.size() + 2 * (std::size_t) padding);

        for (std::size_t i = 0; i < std::min (left.size(), source.size()); ++i)
        {
            const float x = isUsable (source[i]) ? source[i] : 0.0f;
            data[i + (std::size_t) padding] = x;
            buffer->peakLevel = std::max (buffer->peakLevel, std::abs (x));
        }

        for (std::size_t octave = 1; octave < (std::size_t) numOctaves; ++octave)
            buffer->octaves[octave].channels[channel] = halve (buffer->octaves[octave - 1].channels[channel]);
    }

    return buffer;
}
}
