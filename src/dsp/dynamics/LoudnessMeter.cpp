#include "LoudnessMeter.h"
#include "dsp/core/Math.h"

namespace spritz::dsp
{
namespace
{
double toLoudness (double energy)       { return energy > 0 ? std::max (-100.0, 10.0 * std::log10 (energy) - 0.691) : -100.0; }
}

void LoudnessMeter::prepare (double sampleRate)
{
    // BS.1770 gives coefficients for 48 kHz only. These are the analog filters they were
    // derived from, so other rates get the same response.
    {
        const double k = std::tan (pi * 1681.974450955533 / sampleRate), q = 0.7071752369554196;
        const double high = std::pow (10.0, 3.999843853973347 / 20.0), band = std::pow (high, 0.4996667741545416);
        const double a0 = 1.0 + k / q + k * k;
        shelf = { (high + band * k / q + k * k) / a0, 2.0 * (k * k - high) / a0, (high - band * k / q + k * k) / a0,
                  2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
    }
    {
        // The standard leaves this filter's numerator unnormalized at 1, -2, 1.
        const double k = std::tan (pi * 38.13547087602444 / sampleRate), q = 0.5003270373238773;
        const double a0 = 1.0 + k / q + k * k;
        highPass = { 1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) / a0, (1.0 - k / q + k * k) / a0 };
    }

    stepLength = (int) std::lround (sampleRate / stepsPerSecond);
    reset();
}

void LoudnessMeter::reset()
{
    states = {};
    steps.fill (0);
    stepPosition = stepIndex = 0;
    stepEnergy = 0;
    momentaryLoudness = shortTermLoudness = silence;
    restartIntegration();
}

void LoudnessMeter::restartIntegration()
{
    stepsSinceStart = 0;
    momentaryBlocks.reset();
    shortTermBlocks.reset();
    integratedLoudness = silence;
    loudnessRange = 0;
}

bool LoudnessMeter::process (const float* left, const float* right, int numSamples)
{
    const float* inputs[] { left, right };
    bool hasChanged = false;

    for (int start = 0; start < numSamples;)
    {
        const int count = std::min (numSamples - start, stepLength - stepPosition);
        double energy[2];

        for (std::size_t c = 0; c < 2; ++c)
        {
            auto z = states[c];
            double sum = 0;

            for (int n = start; n < start + count; ++n)
            {
                const double x = inputs[c][n];
                const double y = shelf.b0 * x + z[0];
                z[0] = shelf.b1 * x - shelf.a1 * y + z[1];
                z[1] = shelf.b2 * x - shelf.a2 * y;
                const double w = y + z[2];
                z[2] = -2.0 * y - highPass.a1 * w + z[3];
                z[3] = y - highPass.a2 * w;
                sum += w * w;
            }

            states[c] = z;
            energy[c] = sum;
        }

        stepEnergy += energy[0] + energy[1];
        stepPosition += count;
        start += count;

        if (stepPosition == stepLength)
        {
            finishStep();
            hasChanged = true;
        }
    }

    return hasChanged;
}

void LoudnessMeter::finishStep()
{
    steps[(std::size_t) stepIndex] = stepEnergy / stepLength;
    stepIndex = (stepIndex + 1) % shortTermSteps;
    ++stepsSinceStart;
    stepEnergy = 0;
    stepPosition = 0;

    const auto mean = [this] (int count)
    {
        double sum = 0;
        for (int i = 1; i <= count; ++i)
            sum += steps[(std::size_t) ((stepIndex - i + shortTermSteps) % shortTermSteps)];
        return sum / count;
    };

    const double momentaryEnergy = mean (momentarySteps), shortTermEnergy = mean (shortTermSteps);
    momentaryLoudness = (float) toLoudness (momentaryEnergy);
    shortTermLoudness = (float) toLoudness (shortTermEnergy);

    if (stepsSinceStart >= momentarySteps)
    {
        momentaryBlocks.add (momentaryEnergy);
        integratedLoudness = (float) momentaryBlocks.gatedLoudness (-10.0);
    }

    if (stepsSinceStart >= shortTermSteps)
    {
        shortTermBlocks.add (shortTermEnergy);
        loudnessRange = (float) shortTermBlocks.percentileRange (-20.0, 0.1, 0.95);
    }
}

void LoudnessMeter::Histogram::reset()
{
    energies.fill (0);
    counts.fill (0);
}

void LoudnessMeter::Histogram::add (double energy)
{
    const double loudness = toLoudness (energy);

    if (loudness < absoluteGate)
        return;

    const auto bin = (std::size_t) std::min (size - 1, (int) ((loudness - absoluteGate) / step));
    energies[bin] += energy;
    ++counts[bin];
}

int LoudnessMeter::Histogram::firstBinAbove (double loudness) const
{
    return std::clamp ((int) std::lround ((loudness - absoluteGate) / step), 0, size);
}

double LoudnessMeter::Histogram::meanAbove (int firstBin) const
{
    double energy = 0, count = 0;

    for (auto i = (std::size_t) firstBin; i < (std::size_t) size; ++i)
    {
        energy += energies[i];
        count += counts[i];
    }

    return count > 0 ? energy / count : 0.0;
}

double LoudnessMeter::Histogram::gatedLoudness (double relativeGate) const
{
    const double ungated = toLoudness (meanAbove (0));
    return toLoudness (meanAbove (firstBinAbove (ungated + relativeGate)));
}

double LoudnessMeter::Histogram::percentileRange (double relativeGate, double low, double high) const
{
    const auto first = (std::size_t) firstBinAbove (toLoudness (meanAbove (0)) + relativeGate);
    double total = 0;

    for (auto i = first; i < (std::size_t) size; ++i)
        total += counts[i];

    if (total == 0)
        return 0;

    const auto percentile = [&] (double fraction)
    {
        double seen = 0;
        auto i = first;

        for (; i < (std::size_t) size - 1; ++i)
            if (seen += counts[i]; seen > fraction * (total - 1.0))
                break;

        return (double) i * step;
    };

    return percentile (high) - percentile (low);
}
}
