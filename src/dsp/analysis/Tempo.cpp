#include "Tempo.h"
#include "dsp/core/Math.h"
#include <vector>

namespace spritz::dsp
{
double estimateTempo (std::span<const float> strength, double framesPerSecond, double durationSeconds)
{
    constexpr double slowest = 60, fastest = 200, typical = 130;
    const auto lagFor = [&] (double bpm) { return 60.0 * framesPerSecond / bpm; };
    const auto longest = (std::size_t) std::ceil (lagFor (slowest) * 4.0) + 2;
    std::vector<double> correlation (std::min (longest, strength.size() / 2 + 1));

    // Per overlapping frame, so that long lags are not at a disadvantage.
    for (std::size_t lag = 0; lag < correlation.size(); ++lag)
    {
        for (std::size_t i = lag; i < strength.size(); ++i)
            correlation[lag] += (double) strength[i] * strength[i - lag];

        correlation[lag] /= (double) (strength.size() - lag);
    }

    if (correlation.empty() || correlation[0] <= 0.0)
        return 0;

    const auto at = [&] (double lag)
    {
        const auto whole = (std::size_t) lag;

        if (whole + 1 >= correlation.size())
            return -1.0;

        return correlation[whole] + (correlation[whole + 1] - correlation[whole]) * (lag - (double) whole);
    };

    double best = 0, bestScore = 0;

    for (double bpm = slowest; bpm <= fastest; bpm += 0.1)
    {
        // A beat also repeats after two and four beats. The longer lags sharpen the estimate.
        double sum = 0;
        int count = 0;

        for (double multiple : { 1.0, 2.0, 4.0 })
            if (const double value = at (lagFor (bpm) * multiple); value >= 0.0)
            {
                sum += value;
                ++count;
            }

        if (count == 0)
            continue;

        const double octaves = std::log2 (bpm / typical);
        const double score = sum / count * std::exp (-0.5 * octaves * octaves / (0.6 * 0.6));

        if (score > bestScore)
        {
            bestScore = score;
            best = bpm;
        }
    }

    if (best == 0.0 || bestScore < correlation[0] * 0.05)
        return 0;

    const double beats = std::round (durationSeconds * best / 60.0 / 4.0) * 4.0;
    const double asLoop = beats * 60.0 / durationSeconds;
    return beats >= 4.0 && std::abs (asLoop / best - 1.0) < 0.02 ? asLoop : best;
}
}
