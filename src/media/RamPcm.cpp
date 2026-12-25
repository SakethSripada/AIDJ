#include "media/RamPcm.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace spritz
{
namespace
{
constexpr float fileScale = 1.0f / 32768.0f;

struct Survey
{
    float peak = 0;
    bool isFinite = true, isSixteenBit = true;
};

Survey survey (std::span<const float> samples, Survey s)
{
    for (const float x : samples)
    {
        s.isFinite = s.isFinite && std::isfinite (x);
        s.peak = std::max (s.peak, std::abs (x));
        const float steps = x * 32768.0f;
        s.isSixteenBit = s.isSixteenBit && steps == std::floor (steps) && steps >= -32768.0f && steps <= 32767.0f;
    }

    return s;
}

/** The difference of two of these is triangular dither, two steps wide. Seeded, so that loading a
    track twice gives the same samples. */
class Noise
{
public:
    float next()
    {
        state = state * 1664525u + 1013904223u;
        return (float) (state >> 8) * (1.0f / 16777216.0f);
    }

private:
    std::uint32_t state = 0x9e3779b9u;
};
}

RamPcm::RamPcm (Frame frames, int stems, float scale)
    : length (frames), stemCount (stems), gain (scale),
      data ((std::size_t) ((frames + 2 * guardFrames) * stems * 2))
{
}

std::size_t RamPcm::startOf (int stem, int channel) const
{
    return (std::size_t) ((length + 2 * guardFrames) * (stem * 2 + channel) + guardFrames);
}

std::span<const std::int16_t> RamPcm::samples (int stem, int channel) const
{
    return { data.data() + startOf (stem, channel), (std::size_t) length };
}

Result<std::shared_ptr<const RamPcm>> RamPcm::make (std::span<const Stereo> stems)
{
    if (stems.size() != 1 && stems.size() != (std::size_t) numStems)
        return Error { "A track has either one part or " + std::to_string (numStems) + " stems, not " + std::to_string (stems.size()) + "." };

    const auto frames = stems.front()[0].size();
    Survey s;

    for (const auto& stem : stems)
    {
        for (const auto& channel : stem)
        {
            if (channel.size() != frames) return Error { "The channels of a track have to be of the same length." };
            s = survey (channel, s);
        }
    }

    if (! s.isFinite)
        return Error { "The sound contains values that aren't numbers." };

    // Dither may add one step to the loudest sample.
    const float scale = s.isSixteenBit ? fileScale : std::max (fileScale, s.peak / 32765.0f);
    const std::shared_ptr<RamPcm> result (new RamPcm ((Frame) frames, (int) stems.size(), scale));
    Noise noise;

    for (std::size_t stem = 0; stem < stems.size(); ++stem)
    {
        for (int channel = 0; channel < 2; ++channel)
        {
            auto* out = result->data.data() + result->startOf ((int) stem, channel);
            const auto in = stems[stem][(std::size_t) channel];

            for (std::size_t i = 0; i < frames; ++i)
            {
                const float steps = in[i] / scale;
                const float dither = s.isSixteenBit || in[i] == 0.0f ? 0.0f : noise.next() - noise.next();
                out[i] = (std::int16_t) std::clamp (std::floor (steps + dither + 0.5f), -32768.0f, 32767.0f);
            }
        }
    }

    return std::shared_ptr<const RamPcm> (result);
}

Result<std::shared_ptr<const RamPcm>> RamPcm::fromSamples (std::span<const std::int16_t> channels, Frame frames, int stems, float scale)
{
    if (frames < 0 || (stems != 1 && stems != numStems) || channels.size() != (std::size_t) (frames * stems * 2) || ! (scale > 0))
        return Error { "The stored sound of a track is damaged." };

    const std::shared_ptr<RamPcm> result (new RamPcm (frames, stems, scale));

    for (int i = 0; i < stems * 2; ++i)
        std::copy_n (channels.data() + (Frame) i * frames, frames, result->data.data() + result->startOf (i / 2, i % 2));

    return std::shared_ptr<const RamPcm> (result);
}

bool RamPcm::read (int stem, Frame start, std::span<float> left, std::span<float> right) const noexcept
{
    const auto readChannel = [&] (int channel, std::span<float> out)
    {
        const auto count = (Frame) out.size();
        const Frame from = std::clamp<Frame> (-guardFrames - start, 0, count);
        const Frame to = std::clamp<Frame> (length + guardFrames - start, from, count);
        const std::int16_t* const in = data.data() + startOf (stem, channel);
        const float scaleNow = gain;

        std::fill (out.begin(), out.begin() + from, 0.0f);
        std::fill (out.begin() + to, out.end(), 0.0f);

        const std::int16_t* const source = in + (start + from);
        float* const target = out.data() + from;
        for (Frame i = 0; i < to - from; ++i)
            target[i] = (float) source[i] * scaleNow;
    };

    if (stem < 0 || stem >= stemCount)
    {
        std::fill (left.begin(), left.end(), 0.0f);
        std::fill (right.begin(), right.end(), 0.0f);
        return true;
    }

    readChannel (0, left);
    readChannel (1, right);
    return true;
}
}
