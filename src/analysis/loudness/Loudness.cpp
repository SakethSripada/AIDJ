#include "Loudness.h"
#include "dsp/core/Math.h"
#include "dsp/dynamics/LoudnessMeter.h"
#include "dsp/dynamics/TruePeak.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace spritz::analysis
{
namespace
{
float meanAbove (const std::vector<float>& levels, float least)
{
    double sum = 0;
    int count = 0;
    for (float l : levels) if (l >= least) { sum += std::pow (10.0, l / 10.0); ++count; }
    return count > 0 ? (float) (10.0 * std::log10 (sum / count)) : dsp::LoudnessMeter::silence;
}

float loudSectionsOf (const std::vector<float>& levels)
{
    constexpr float nearly = 2;                 // LU
    if (levels.empty()) return dsp::LoudnessMeter::silence;
    auto sorted = levels;
    const auto place = sorted.begin() + (std::ptrdiff_t) (0.9 * (double) (sorted.size() - 1));
    std::nth_element (sorted.begin(), place, sorted.end());
    return meanAbove (levels, *place - nearly);
}

float truePeakOf (const std::vector<float>& channel, float peak)
{
    for (float x : channel) peak = std::max (peak, std::abs (x));

    // Between samples that are all less than half as high there can only be a higher peak if nearly all of the
    // sound is ultrasonic, so most of a track needs no interpolation.
    constexpr float neverReached = 1.0e9f;
    const auto count = (std::int64_t) channel.size();
    const auto at = [&] (std::int64_t i) { return i >= 0 && i < count ? std::abs (channel[(std::size_t) i]) : 0.0f; };
    dsp::TruePeakDetector detector;

    for (std::int64_t i = 0; i < count + dsp::TruePeakDetector::latency; ++i)
    {
        const auto n = i - dsp::TruePeakDetector::latency;
        const bool canBeHigher = 2 * std::max ({ at (n - 1), at (n), at (n + 1), at (n + 2) }) > peak;
        peak = std::max (peak, detector.next (i < count ? channel[(std::size_t) i] : 0.0f, canBeHigher ? peak : neverReached));
    }

    return peak;
}
}

Loudness measureLoudness (const Audio& audio)
{
    dsp::LoudnessMeter meter;
    meter.prepare (audio.sampleRate);
    std::vector<float> shortTerm;
    const auto frames = (std::int64_t) std::min (audio.channels[0].size(), audio.channels[1].size());

    for (std::int64_t from = 0, step = 0; from < frames; from += step)
    {
        step = std::min<std::int64_t> (meter.samplesUntilUpdate(), frames - from);
        // The first values are averages with the silence before the track.
        if (meter.process (audio.channels[0].data() + from, audio.channels[1].data() + from, (int) step) && (double) (from + step) >= 3 * audio.sampleRate - 1)
            shortTerm.push_back (meter.shortTerm());
    }

    Loudness result { meter.integrated(), loudSectionsOf (shortTerm), 0 };
    if (shortTerm.empty()) result.loudSections = result.integrated;
    result.truePeak = dsp::gainToDb (truePeakOf (audio.channels[1], truePeakOf (audio.channels[0], 0)), -100);
    return result;
}
}
