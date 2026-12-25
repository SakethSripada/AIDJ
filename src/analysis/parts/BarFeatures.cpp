#include "analysis/parts/BarFeatures.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace spritz::analysis
{
namespace
{
constexpr int numBands = SoundFrames::numBands;

float decibels (double power)       { return (float) (10 * std::log10 (power + 1.0e-10)); }

/** The weighting of ITU-R BS.1770 as a function of frequency: less below 60 Hz, 4 dB more above 2 kHz. */
double earWeight (double hz)
{
    const double lows = hz * hz / (hz * hz + 38.0 * 38.0), shelf = 1 + 1.51 / (1 + std::pow (1500.0 / hz, 4.0));
    return lows * lows * shelf;
}

struct Ranges
{
    int lowEnd = SoundFrames::bandAt (150), middleEnd = SoundFrames::bandAt (2500), highStart = SoundFrames::bandAt (4000), riseStart = SoundFrames::bandAt (500),
        toneStart = SoundFrames::bandAt (200), toneEnd = SoundFrames::bandAt (4000), attackStart = SoundFrames::bandAt (5000);
    std::array<double, numBands> weights {};

    Ranges()
    {
        for (int band = 0; band < numBands; ++band)
            weights[(std::size_t) band] = earWeight (std::sqrt (SoundFrames::lowestOf (band) * SoundFrames::lowestOf (band + 1)));
    }
};

double sum (const SoundFrames::Bands& bands, int from, int to)
{
    return std::accumulate (bands.begin() + from, bands.begin() + to, 0.0);
}

/** Around each beat, how far the lows jump from just before it to just after it, as a part of the higher. */
float kickOf (const SoundFrames& frames, const BeatGrid& grid, int bar, int lowEnd)
{
    std::vector<float> jumps;

    for (int beat = 0; beat < grid.beatsPerBar; ++beat)
    {
        const auto at = frames.frameAt (grid.secondsAt (bar * grid.beatsPerBar + beat));
        double before = 1e9, after = 0;
        for (auto f = at - std::min<std::size_t> (at, 5); f < at; ++f) before = std::min (before, sum (frames.power[f], 0, lowEnd));
        for (auto f = at; f < std::min (at + 4, frames.power.size()); ++f) after = std::max (after, sum (frames.power[f], 0, lowEnd));
        jumps.push_back (after > 1.0e-6 && before < after ? (float) (1 - std::sqrt (before / after)) : 0.0f);
    }

    // Half-time drums have a kick on two beats of four, or on one and a half.
    std::ranges::sort (jumps, std::greater {});
    return jumps.size() < 2 ? 0 : 0.5f * (jumps[0] + jumps[1]);
}

/** Moments at which the sound gets clearly louder in several bands at once. */
float countAttacks (const SoundFrames& frames, std::size_t from, std::size_t to)
{
    constexpr float floor = 1.0e-6f;
    int count = 0;
    bool wasRising = false;

    for (auto f = std::max<std::size_t> (from, 2); f < to; ++f)
    {
        int bands = 0;
        for (std::size_t band = 0; band < numBands; ++band)
            if (frames.power[f][band] > 2 * (std::max (frames.power[f - 1][band], frames.power[f - 2][band]) + floor)) ++bands;

        const bool rises = bands >= 4;
        if (rises && ! wasRising) ++count;
        wasRising = rises;
    }

    return (float) count;
}
}

std::vector<BarFeatures> measureBars (const SoundFrames& frames, const BeatGrid& grid, int bars)
{
    const Ranges ranges;
    std::vector<BarFeatures> result ((std::size_t) std::max (bars, 0));
    if (frames.power.empty()) return result;

    for (int bar = 0; bar < bars; ++bar)
    {
        auto& features = result[(std::size_t) bar];
        const auto from = frames.frameAt (grid.secondsAt (bar * grid.beatsPerBar));
        const auto to = std::max (from + 2, std::min (frames.frameAt (grid.secondsAt ((bar + 1) * grid.beatsPerBar)), frames.power.size()));
        const auto count = std::min (to, frames.power.size()) - from;
        if (count == 0) continue;

        std::array<double, numBands> means {};
        std::vector<double> lows, tones;
        double attacks = 0, firstHalf = 0, secondHalf = 0;

        for (auto f = from; f < from + count; ++f)
        {
            const auto& now = frames.power[f];
            for (std::size_t band = 0; band < numBands; ++band) means[band] += now[band] / (double) count;
            lows.push_back (sum (now, 0, ranges.lowEnd));
            (f - from < count / 2 ? firstHalf : secondHalf) += sum (now, ranges.riseStart, numBands);

            tones.push_back (sum (now, ranges.toneStart, ranges.toneEnd));
            if (f > 0) attacks += std::max (0.0, std::sqrt (sum (now, ranges.attackStart, numBands)) - std::sqrt (sum (frames.power[f - 1], ranges.attackStart, numBands)));
        }

        double weighted = 0;
        for (std::size_t band = 0; band < numBands; ++band)
        {
            features.spectrum[band] = decibels (means[band]);
            weighted += means[band] * ranges.weights[band];
        }

        const auto range = [&] (int a, int b) { return decibels (std::accumulate (means.begin() + a, means.begin() + b, 0.0)); };
        features.loudness = decibels (2 * weighted) - 0.7f;
        features.low = range (0, ranges.lowEnd);
        features.middle = range (ranges.lowEnd, ranges.middleEnd);
        features.high = range (ranges.highStart, numBands);
        features.kick = kickOf (frames, grid, bar, ranges.lowEnd);
        features.attacks = (float) (attacks / (double) count * frames.perSecond);
        features.busy = countAttacks (frames, from, from + count) / (float) count * (float) frames.perSecond;
        features.rising = decibels (secondHalf / (double) std::max<std::size_t> (count - count / 2, 1)) - decibels (firstHalf / (double) std::max<std::size_t> (count / 2, 1));

        const auto part = [] (std::vector<double>& values, double share)
        {
            const auto at = values.begin() + (std::ptrdiff_t) ((double) (values.size() - 1) * share);
            std::nth_element (values.begin(), at, values.end());
            return decibels (*at);
        };
        features.bass = part (lows, 0.33);
        features.tones = part (tones, 0.4);
    }

    return result;
}
}
