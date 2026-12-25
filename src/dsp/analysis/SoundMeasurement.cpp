#include "SoundMeasurement.h"
#include <cmath>

namespace spritz::dsp
{
namespace
{
constexpr float silence = -100.0f;

float decibels (double gain)        { return gain > 1.0e-5 ? (float) (20.0 * std::log10 (gain)) : silence; }
}

void SoundMeasurement::prepare (double sampleRate)
{
    meter.prepare (sampleRate);
    peakMeter.prepare (sampleRate);
    bandLevels.prepare (sampleRate);
    shortTerm = LoudnessMeter::silence;
    highestPeak = highestSample = 0;
    energy = squares = 0;
    samples = 0;
}

void SoundMeasurement::process (const float* left, const float* right, int numSamples)
{
    bandLevels.process (left, right, numSamples);

    for (int start = 0; start < numSamples;)
    {
        // Ends where the loudness is updated, so that every value of it is seen.
        const int length = std::min ({ blockSize, numSamples - start, meter.samplesUntilUpdate() });
        const float *l = left + start, *r = right + start;

        if (meter.process (l, r, length))
        {
            shortTerm = std::max (shortTerm, meter.shortTerm());
            if (meter.momentary() > LoudnessMeter::silence) energy += std::pow (10.0, meter.momentary() / 10.0);
        }

        peakMeter.process (l, r, length);
        highestPeak = std::max (highestPeak, peakMeter.value());

        for (int n = 0; n < length; ++n)
        {
            highestSample = std::max ({ highestSample, std::abs (l[n]), std::abs (r[n]) });
            squares += 0.5 * ((double) l[n] * l[n] + (double) r[n] * r[n]);
        }

        start += length;
        samples += length;
    }
}

float SoundMeasurement::truePeak() const        { return decibels (std::max (highestPeak, highestSample)); }
float SoundMeasurement::crest() const           { return squares > 0 ? decibels (highestSample) - decibels (std::sqrt (squares / (double) samples)) : 0.0f; }
}
