#include "PeakLimiter.h"
#include <utility>

namespace spritz::dsp
{
namespace
{
// Holding the gain for half a period of a 50 Hz tone keeps it still within each note, so
// limiting bass doesn't distort it.
constexpr double holdSeconds = 0.01;
constexpr double automaticFastRelease = 0.04, automaticSlowRelease = 0.4, automaticCharge = 0.1, slowShare = 0.6;

// The box filters sum fixed-point numbers, which never drift the way a running sum of
// floating-point numbers does. A reduction of zero gives a gain of exactly 1.
constexpr double fixedPointOne = 1 << 30;

// Keeps the rounding of the last multiplication from landing above the ceiling.
constexpr float roundingMargin = 1.0f - 2.0e-7f;
}

void PeakLimiter::prepare (double newSampleRate, double lookaheadSeconds)
{
    sampleRate = newSampleRate;
    const int lookahead = std::max (2, (int) std::lround (lookaheadSeconds * sampleRate));
    const int first = lookahead / 2, second = lookahead - first;
    const int boxDelay = lookahead - 2;

    latency = boxDelay + TruePeakDetector::latency;
    window = boxDelay + 1 + (int) std::lround (holdSeconds * sampleRate);
    scale = 1.0 / (fixedPointOne * first * second);

    for (auto& c : channels)
    {
        c.reduction.prepare (window);
        c.firstBox.assign ((std::size_t) first, 0);
        c.secondBox.assign ((std::size_t) second, 0);
        c.delay.assign ((std::size_t) latency, 0.0f);
    }

    slowRelease = onePoleCoefficient (automaticSlowRelease, sampleRate);
    slowCharge = onePoleCoefficient (automaticCharge, sampleRate);
    setSettings (settings);
    reset();
}

void PeakLimiter::reset()
{
    for (auto& c : channels)
    {
        c.detector.reset();
        c.reduction.reset();
        c.previousPeak = 0;
        c.fast = c.slow = 0;
        c.firstSum = c.secondSum = 0;
        std::fill (c.firstBox.begin(), c.firstBox.end(), 0);
        std::fill (c.secondBox.begin(), c.secondBox.end(), 0);
        std::fill (c.delay.begin(), c.delay.end(), 0.0f);
    }

    firstPosition = secondPosition = delayPosition = 0;
}

void PeakLimiter::setSettings (const Settings& newSettings)
{
    settings = newSettings;
    release = onePoleCoefficient (settings.isReleaseAutomatic ? automaticFastRelease : settings.releaseSeconds, sampleRate);
}

double PeakLimiter::reductionFor (Channel& c, float x, float ceiling)
{
    // Runs in both modes, so switching between them doesn't change the timing.
    const float between = c.detector.next (x, settings.isTruePeak ? ceiling : 1.0e30f);
    const float delayed = std::abs (c.detector.delayed());

    if (! settings.isTruePeak)
    {
        c.previousPeak = 0;
        return delayed > ceiling ? 1.0 - (double) ceiling / delayed : 0.0;
    }

    // `between` covers from this sample to the next, and a sample must respect both sides.
    const float peak = std::max (delayed, std::max (between, c.previousPeak));
    c.previousPeak = between;
    return peak > ceiling ? 1.0 - (double) ceiling / peak : 0.0;
}

float PeakLimiter::smoothedGain (Channel& c, double reduction)
{
    const double held = c.reduction.push (reduction, window);

    c.fast = held > c.fast ? held : c.fast + release * (held - c.fast);
    c.slow += (held * slowShare > c.slow ? slowCharge : slowRelease) * (held * slowShare - c.slow);

    if (settings.isReleaseAutomatic)
        c.fast = std::max (c.fast, c.slow);

    // Rounding the reduction up keeps the gain on the safe side.
    const auto fixed = (std::int64_t) std::ceil (c.fast * fixedPointOne);
    c.firstSum += fixed - std::exchange (c.firstBox[firstPosition], fixed);
    c.secondSum += c.firstSum - std::exchange (c.secondBox[secondPosition], c.firstSum);
    return (float) (1.0 - (double) c.secondSum * scale);
}

float PeakLimiter::process (float* left, float* right, int numSamples, const float* ceiling, const float* link)
{
    const float margin = settings.isTruePeak ? dbToGain (-truePeakMarginDb) : roundingMargin;
    float* signals[] { left, right };
    float smallest = 1;

    for (int n = 0; n < numSamples; ++n)
    {
        const float target = ceiling[n] * margin;
        const double reductions[] { reductionFor (channels[0], left[n], target), reductionFor (channels[1], right[n], target) };
        const double together = std::max (reductions[0], reductions[1]);

        for (std::size_t c = 0; c < channels.size(); ++c)
        {
            auto& channel = channels[c];
            const float gain = smoothedGain (channel, reductions[c] + link[n] * (together - reductions[c]));
            smallest = std::min (smallest, gain);
            signals[c][n] = gain * std::exchange (channel.delay[delayPosition], signals[c][n]);
        }

        firstPosition = firstPosition + 1 == channels[0].firstBox.size() ? 0 : firstPosition + 1;
        secondPosition = secondPosition + 1 == channels[0].secondBox.size() ? 0 : secondPosition + 1;
        delayPosition = delayPosition + 1 == channels[0].delay.size() ? 0 : delayPosition + 1;
    }

    return smallest;
}
}
