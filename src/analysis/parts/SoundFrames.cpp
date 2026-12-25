#include "analysis/parts/SoundFrames.h"

#include "dsp/core/Math.h"
#include "dsp/spectral/Fft.h"
#include <algorithm>
#include <cmath>

namespace spritz::analysis
{
namespace
{
constexpr int length = 2048, hop = length / 2;
constexpr double lowest = 30, highest = 16000;
}

double SoundFrames::lowestOf (int band)         { return lowest * std::pow (highest / lowest, (double) band / numBands); }

int SoundFrames::bandAt (double hz)
{
    return std::clamp ((int) std::floor (std::log (hz / lowest) / std::log (highest / lowest) * numBands), 0, numBands - 1);
}

std::size_t SoundFrames::frameAt (double seconds) const
{
    return power.empty() ? 0 : (std::size_t) std::clamp<double> (std::round (seconds * perSecond), 0, (double) power.size() - 1);
}

SoundFrames SoundFrames::of (const Audio& sound)
{
    SoundFrames result;
    result.perSecond = sound.sampleRate / hop;
    const auto count = (std::int64_t) sound.frames();
    if (count == 0) return result;

    dsp::Fft fft (length);
    dsp::AlignedVector window (length), time (length), bins (length);
    double windowPower = 0;

    for (std::size_t i = 0; i < length; ++i)
    {
        window[i] = (float) (0.5 - 0.5 * std::cos (dsp::twoPi * (double) i / length));
        windowPower += window[i] * window[i];
    }

    // The lowest bands are narrower than a bin, so a bin counts for each band in proportion.
    const double binWidth = sound.sampleRate / length;
    std::vector<std::array<float, numBands>> shares (length / 2);

    for (std::size_t bin = 1; bin < length / 2; ++bin)
        for (int band = 0; band < numBands; ++band)
        {
            const double from = std::max (lowestOf (band), ((double) bin - 0.5) * binWidth), to = std::min (lowestOf (band + 1), ((double) bin + 0.5) * binWidth);
            shares[bin][(std::size_t) band] = (float) std::max (0.0, (to - from) / binWidth);
        }

    result.power.resize ((std::size_t) (count / hop + 1));
    const auto scale = (float) (2.0 / (length * windowPower) / 2.0);

    for (std::size_t f = 0; f < result.power.size(); ++f)
    {
        auto& bands = result.power[f];
        bands.fill (0);

        for (const auto& channel : sound.channels)
        {
            const auto start = (std::int64_t) f * hop - length / 2;

            for (std::int64_t i = 0; i < length; ++i)
            {
                const auto n = start + i;
                time[(std::size_t) i] = n >= 0 && n < count ? channel[(std::size_t) n] * window[(std::size_t) i] : 0.0f;
            }

            fft.forward (time.data(), bins.data());

            for (std::size_t bin = 1; bin < length / 2; ++bin)
            {
                const float energy = (bins[2 * bin] * bins[2 * bin] + bins[2 * bin + 1] * bins[2 * bin + 1]) * scale;
                for (std::size_t band = 0; band < numBands; ++band) bands[band] += energy * shares[bin][band];
            }
        }
    }

    return result;
}
}
