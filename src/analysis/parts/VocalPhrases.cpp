#include "analysis/parts/VocalPhrases.h"

#include <algorithm>
#include <cmath>

namespace spritz::analysis
{
namespace
{
/** The value that so many of 1 are below. */
float quantile (std::vector<float> values, double share)
{
    if (values.empty()) return 0;
    const auto at = values.begin() + (std::ptrdiff_t) (share * (double) (values.size() - 1));
    std::nth_element (values.begin(), at, values.end());
    return *at;
}

/** Averages over so many values to each side, so that consonants aren't holes. */
std::vector<float> smoothed (const std::vector<float>& values, std::size_t reach)
{
    std::vector<double> sums (values.size() + 1);
    for (std::size_t i = 0; i < values.size(); ++i) sums[i + 1] = sums[i] + values[i];
    std::vector<float> result (values.size());

    for (std::size_t i = 0; i < values.size(); ++i)
    {
        const auto from = i - std::min (i, reach), to = std::min (i + reach + 1, values.size());
        result[i] = (float) ((sums[to] - sums[from]) / (double) (to - from));
    }

    return result;
}

float ratio (float decibels)        { return std::pow (10.0f, decibels / 10); }
}

VoiceCurve voiceCurveOf (const Audio& voice, const Audio& everything)
{
    constexpr std::size_t hop = 1024;
    VoiceCurve curve;
    curve.perSecond = voice.sampleRate / (double) hop;
    curve.start = 0.5 / curve.perSecond;

    const auto energies = [] (const Audio& sound)
    {
        std::vector<float> result (sound.frames() / hop);
        for (const auto& channel : sound.channels)
            for (std::size_t n = 0; n < result.size() * hop; ++n) result[n / hop] += channel[n] * channel[n];
        return result;
    };

    curve.voice = energies (voice);
    curve.everything = energies (everything);
    return curve;
}

std::vector<BeatSpan> findVocalPhrases (const VoiceCurve& curve, const BeatGrid& grid)
{
    const auto voice = smoothed (curve.voice, 2), everything = smoothed (curve.everything, 10);
    const float loudVoice = quantile (voice, 0.95), loud = quantile (everything, 0.8);

    // Separation always leaves traces of other instruments in the voice.
    if (loudVoice < loud * ratio (-16)) return {};

    const float enough = loudVoice * ratio (-12), little = loudVoice * ratio (-22);
    std::vector<BeatSpan> phrases;

    for (std::size_t i = 0; i < voice.size(); ++i)
    {
        const auto stands = [&] (std::size_t n) { return voice[n] > enough && voice[n] > everything[n] * ratio (-16); };
        if (! stands (i)) continue;

        // From where it is clear, the phrase reaches to both sides for as long as anything is left of it.
        auto from = i, to = i;
        while (from > 0 && voice[from - 1] > little && curve.secondsAt ((double) i) - curve.secondsAt ((double) from) < 0.3) --from;
        while (to + 1 < voice.size() && voice[to + 1] > little && (stands (to + 1) || voice[to + 1] > everything[to + 1] * ratio (-22))) ++to;
        i = to;

        const BeatSpan span { grid.beatAt (curve.secondsAt ((double) from - 0.5)), grid.beatAt (curve.secondsAt ((double) to + 0.5)) };
        constexpr double breath = 1.5;
        if (! phrases.empty() && span.start - phrases.back().end < breath) phrases.back().end = std::max (phrases.back().end, span.end);
        else phrases.push_back (span);
    }

    std::erase_if (phrases, [] (const BeatSpan& span) { return span.end - span.start < 0.5; });
    return phrases;
}

std::vector<float> vocalActivity (const VoiceCurve& curve, const std::vector<BeatSpan>& phrases, const BeatGrid& grid, int bars)
{
    std::vector<float> levels ((std::size_t) std::max (bars, 0));

    for (const auto& phrase : phrases)
        for (int bar = std::max (0, (int) std::floor (phrase.start / grid.beatsPerBar)); bar < bars && bar * grid.beatsPerBar < phrase.end; ++bar)
        {
            const double from = std::max (phrase.start, (double) bar * grid.beatsPerBar), to = std::min (phrase.end, (bar + 1.0) * grid.beatsPerBar);
            const auto indexAt = [&] (double beat) { return (std::size_t) std::clamp ((grid.secondsAt (beat) - curve.start) * curve.perSecond, 0.0, (double) curve.voice.size()); };
            double sum = 0;
            for (auto i = indexAt (from); i < indexAt (to); ++i) sum += curve.voice[i];
            const double barLength = (grid.secondsAt ((bar + 1.0) * grid.beatsPerBar) - grid.secondsAt ((double) bar * grid.beatsPerBar)) * curve.perSecond;
            levels[(std::size_t) bar] += (float) (sum / std::max (barLength, 1.0));
        }

    std::vector<float> sung;
    for (auto& level : levels)
    {
        level = std::sqrt (level);
        if (level > 0) sung.push_back (level);
    }
    const float usual = quantile (sung, 0.8);
    for (auto& level : levels) level = usual > 0 ? std::min (level / usual, 1.0f) : 0.0f;
    return levels;
}
}
