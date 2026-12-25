#include "Decoders.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>

namespace spritz::analysis
{
namespace
{
constexpr std::size_t framesPerReport = 1 << 17;
constexpr double longest = 8 * 3600;                // seconds. A longer file is damaged, or not music

enum Place : unsigned char { left, right, center, bass, surroundLeft, surroundRight, surroundCenter };

std::vector<Place> placesOf (int channels, ChannelOrder order)
{
    if (order == ChannelOrder::vorbis)
    {
        switch (channels)
        {
            case 3:     return { left, center, right };
            case 4:     return { left, right, surroundLeft, surroundRight };
            case 5:     return { left, center, right, surroundLeft, surroundRight };
            case 6:     return { left, center, right, surroundLeft, surroundRight, bass };
            case 7:     return { left, center, right, surroundLeft, surroundRight, surroundCenter, bass };
            case 8:     return { left, center, right, surroundLeft, surroundRight, surroundLeft, surroundRight, bass };
            default:    break;
        }
    }

    switch (channels)
    {
        case 1:     return { center };
        case 3:     return { left, right, center };
        case 4:     return { left, right, surroundLeft, surroundRight };
        case 5:     return { left, right, center, surroundLeft, surroundRight };
        case 6:     return { left, right, center, bass, surroundLeft, surroundRight };
        case 7:     return { left, right, center, bass, surroundCenter, surroundLeft, surroundRight };
        case 8:     return { left, right, center, bass, surroundLeft, surroundRight, surroundLeft, surroundRight };
        default:    return { left, right };         // of what has even more channels, the first two
    }
}

std::array<float, 2> sharesOf (Place place)
{
    constexpr float half = std::numbers::sqrt2_v<float> / 2;

    switch (place)
    {
        case left:              return { 1, 0 };
        case right:             return { 0, 1 };
        case center:            return { half, half };
        case surroundLeft:      return { half, 0 };
        case surroundRight:     return { 0, half };
        case surroundCenter:    return { 0.5f, 0.5f };
        case bass:              break;
    }

    return { 0, 0 };
}

/** Only files of floating-point samples can contain any of this, and then only by a mistake. */
float tamed (float x)       { return std::isfinite (x) ? std::clamp (x, -16.0f, 16.0f) : 0.0f; }
}

bool Sink::start (double sampleRate, int numChannels, ChannelOrder order, std::int64_t numFrames)
{
    if (! (sampleRate >= 2000 && sampleRate <= 1'000'000) || numChannels < 1 || numChannels > 256) return false;
    if (frames() > 0 && sampleRate != audio.sampleRate) return false;

    audio.sampleRate = sampleRate;
    channels = numChannels;
    shares.clear();

    if (channels > 2)
    {
        float sum = 0;
        for (const auto place : placesOf (channels, order)) shares.push_back (sharesOf (place));
        for (const auto& s : shares) sum += s[0];
        for (auto& s : shares) s = { s[0] / sum, s[1] / sum };
    }

    expected = std::max<std::int64_t> (0, numFrames);

    if (expected > 0 && (double) expected < sampleRate * 1200)
        for (auto& c : audio.channels) c.reserve ((std::size_t) expected);

    return true;
}

bool Sink::add (const float* samples, std::size_t count)
{
    const auto old = frames();
    if ((double) (old + count) > longest * audio.sampleRate) return false;

    for (auto& c : audio.channels) c.resize (old + count);
    float* const outLeft = audio.channels[0].data() + old;
    float* const outRight = audio.channels[1].data() + old;

    if (channels <= 2)
    {
        const std::size_t second = channels == 2 ? 1 : 0, step = (std::size_t) channels;

        for (std::size_t i = 0; i < count; ++i)
        {
            outLeft[i] = tamed (samples[i * step]);
            outRight[i] = tamed (samples[i * step + second]);
        }
    }
    else
    {
        for (std::size_t i = 0; i < count; ++i)
        {
            float l = 0, r = 0;

            for (std::size_t c = 0; c < shares.size(); ++c)
            {
                const float x = tamed (samples[i * (std::size_t) channels + c]);
                l += x * shares[c][0];
                r += x * shares[c][1];
            }

            outLeft[i] = l;
            outRight[i] = r;
        }
    }

    return report();
}

bool Sink::addSilence (std::size_t count)
{
    if ((double) (frames() + count) > longest * audio.sampleRate) return false;
    for (auto& c : audio.channels) c.resize (c.size() + count);
    return report();
}

void Sink::cutTo (std::size_t count)
{
    for (auto& c : audio.channels) c.resize (std::min (c.size(), count));
}

bool Sink::report()
{
    if (! progress || frames() < reportAt) return ! isCancelled;

    reportAt = frames() + framesPerReport;
    const double done = expected > 0 ? std::min (1.0, (double) frames() / (double) expected) : 0.0;
    isCancelled = ! progress (done);
    return ! isCancelled;
}
}
