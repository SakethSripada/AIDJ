#include "Waveshaper.h"

namespace spritz::dsp
{
void Waveshaper::prepare (const Options& options)
{
    oversampler.prepare ({ options.factor, options.filter, options.sampleRate, options.maxBlockSize, AntialiasedCurve::delayOf (options.factor) });
    curve.prepare (options.factor, options.maxBlockSize);
}

void Waveshaper::reset()
{
    oversampler.reset();
    curve.reset();
}

void Waveshaper::process (float* left, float* right, int numSamples, const Control& control)
{
    const auto high = oversampler.up (left, right, numSamples);
    float* signals[] { high.left, high.right };
    curve.process (signals, numSamples, control);
    oversampler.down (left, right, numSamples);
}
}
