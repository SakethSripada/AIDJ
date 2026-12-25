#include "LevelDetector.h"
#include "dsp/core/FastMath.h"

namespace spritz::dsp
{
void LevelDetector::prepare (double newRate)
{
    sampleRate = newRate;
    rmsShare.prepare (sampleRate, 0.02);
    link.prepare (sampleRate, 0.02);
    reset();
}

void LevelDetector::reset()
{
    rmsShare.snap (rmsShare.targetValue());
    link.snap (link.targetValue());
    meanSquares = {};
}

bool LevelDetector::process (const float* const* audio, float* const* levelsDb, int numSamples)
{
    alignas (16) std::array<float, maxChunk> shares, links, power;
    const bool isFullyLinked = ! link.isMoving() && link.targetValue() == 1.0f;
    const bool isPeakOnly = ! rmsShare.isMoving() && rmsShare.targetValue() == 0.0f;
    link.fill (links.data(), numSamples);
    rmsShare.fill (shares.data(), numSamples);

    for (std::size_t c = 0; c < meanSquares.size(); ++c)
    {
        const float* input = audio[c];
        float* levels = levelsDb[c];
        double meanSquare = meanSquares[c];

        for (int n = 0; n < numSamples; ++n)
        {
            const double x = input[n];
            meanSquare += rmsCoefficient * (x * x - meanSquare);
            power[(std::size_t) n] = (float) meanSquare;
        }

        meanSquares[c] = meanSquare;

        for (int n = 0; n < numSamples; ++n)
            levels[n] = fastGainToDb (std::max (std::abs (input[n]), quietest));

        if (! isPeakOnly)
            for (int n = 0; n < numSamples; ++n)
            {
                const float rms = 0.5f * fastGainToDb (std::max (power[(std::size_t) n], quietest * quietest));
                levels[n] += shares[(std::size_t) n] * (rms - levels[n]);
            }
    }

    for (int n = 0; n < numSamples; ++n)
    {
        const float left = levelsDb[0][n], right = levelsDb[1][n], louder = std::max (left, right);
        levelsDb[0][n] = left + links[(std::size_t) n] * (louder - left);
        levelsDb[1][n] = right + links[(std::size_t) n] * (louder - right);
    }

    return isFullyLinked;
}
}
