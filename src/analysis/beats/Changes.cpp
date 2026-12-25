#include "Changes.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace spritz::analysis
{
namespace
{
using Bands = std::array<double, MelSpectrogram::numBands>;

/** Sums of what sounds during each beat, from the first on, so that any stretch is one difference. */
std::vector<Bands> sumsOverBeats (const MelSpectrogram& mel, std::span<const double> beats)
{
    std::vector<Bands> sums (1);
    sums.front().fill (0);
    const auto frameAt = [&] (double seconds) { return (std::size_t) std::clamp (seconds * MelSpectrogram::framesPerSecond + 0.5, 0.0, (double) mel.frames()); };

    for (std::size_t i = 0; i < beats.size(); ++i)
    {
        auto next = sums.back();
        const auto from = frameAt (beats[i]), to = i + 1 < beats.size() ? frameAt (beats[i + 1]) : mel.frames();
        for (auto f = from; f < to; ++f)
        {
            const auto frame = mel.frame (f);
            for (std::size_t b = 0; b < next.size(); ++b) next[b] += frame[b] / (double) (to - from);
        }
        sums.push_back (next);
    }

    return sums;
}

void addChanges (const std::vector<Bands>& sums, std::size_t width, double weight, std::vector<double>& result)
{
    const auto count = result.size();
    if (count < 2 * width) return;
    std::vector<double> changes (count, 0.0);

    for (std::size_t i = width; i + width <= count; ++i)
    {
        double sum = 0;
        for (std::size_t b = 0; b < sums[i].size(); ++b)
        {
            const double difference = sums[i + width][b] - 2 * sums[i][b] + sums[i - width][b];
            sum += difference * difference;
        }
        changes[i] = std::sqrt (sum) / (double) width;
    }

    std::vector<double> peaks (count, 0.0);
    double total = 1.0e-9;
    for (std::size_t i = 0; i < count; ++i)
    {
        double around = 0;
        for (std::size_t k = i < 2 ? 0 : i - 2; k < std::min (count, i + 3); ++k) if (k != i) around = std::max (around, changes[k]);
        peaks[i] = std::max (0.0, changes[i] - around);
        total += peaks[i];
    }

    for (std::size_t i = 0; i < count; ++i) result[i] += weight * peaks[i] / total;
}
}

std::vector<double> changesAt (const MelSpectrogram& mel, std::span<const double> beats)
{
    std::vector<double> result (beats.size(), 0.0);
    const auto sums = sumsOverBeats (mel, beats);
    addChanges (sums, 4, 2, result);
    addChanges (sums, 8, 1, result);
    return result;
}
}
