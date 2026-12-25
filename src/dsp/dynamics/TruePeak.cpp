#include "TruePeak.h"
#include "dsp/core/Kaiser.h"
#include <utility>

namespace spritz::dsp
{
void TruePeakDetector::reset()
{
    history.fill (0);
    cells.fill (0);
    position = 0;
    lastPoint = 0;
    largestGain();
}

const TruePeakDetector::Table& TruePeakDetector::table()
{
    static const Table result = []
    {
        Table t {};

        for (std::size_t phase = 0; phase < phases; ++phase)
        {
            std::array<double, length> taps;
            double sum = 0;

            for (std::size_t i = 0; i < length; ++i)
            {
                // Newest is last. A phase of zero reads the sample `latency` before it.
                const double distance = (double) i - (length - 1.0 - latency) - (double) phase / phases;
                taps[i] = sinc (distance) * kaiserWindow (distance / (length / 2.0), 10.0);
                sum += taps[i];
            }

            for (std::size_t i = 0; i < length; ++i)
                t[i][phase] = (float) (taps[i] / sum);
        }

        return t;
    }();

    return result;
}

float TruePeakDetector::largestGain()
{
    static const float result = []
    {
        float largest = 0;

        for (std::size_t phase = 0; phase < phases; ++phase)
        {
            float sum = 0;
            for (auto& taps : table())
                sum += std::abs (taps[phase]);
            largest = std::max (largest, sum);
        }

        return largest * 1.0001f;
    }();

    return result;
}

float TruePeakDetector::interpolate (float floor)
{
    const float* window = history.data() + position;
    constexpr std::size_t strides = 4;

    // Four independent sums, because one would spend its time waiting for each addition to finish.
    Float4 lows[strides], highs[strides];

    for (std::size_t s = 0; s < strides; ++s)
        lows[s] = highs[s] = Float4 (0.0f);

    const auto& taps = table();

    for (std::size_t i = 0; i < length; i += strides)
        for (std::size_t s = 0; s < strides; ++s)
        {
            const auto x = Float4 (window[i + s]);
            lows[s] = lows[s] + x * Float4::load (taps[i + s].data());
            highs[s] = highs[s] + x * Float4::load (taps[i + s].data() + 4);
        }

    const auto low = (lows[0] + lows[1]) + (lows[2] + lows[3]);
    const auto high = (highs[0] + highs[1]) + (highs[2] + highs[3]);
    const float highest = maxLane (max (abs (low), abs (high)));

    // The points of this sample, between the last one before it and the first one after.
    float points[phases + 2];
    low.store (points + 1);
    high.store (points + 5);
    points[0] = std::exchange (lastPoint, points[phases]);
    points[phases + 1] = window[length - latency];

    constexpr float mostAdded = 1.05f;

    if (highest * mostAdded < floor)
        return highest;

    float peak = highest;

    for (std::size_t i = 1; i <= phases; ++i)
    {
        const float sign = points[i] < 0.0f ? -1.0f : 1.0f;
        const float center = sign * points[i], before = sign * points[i - 1], after = sign * points[i + 1];

        if (center * mostAdded > highest && center >= before && center >= after)
        {
            const float curvature = 2.0f * center - before - after;

            if (curvature > 0.0f)
                peak = std::max (peak, center + std::min ((mostAdded - 1.0f) * center, (after - before) * (after - before) / (8.0f * curvature)));
        }
    }

    return peak;
}
}
