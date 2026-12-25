#pragma once

#include "dsp/nonlinear/AntialiasedCurve.h"
#include "dsp/resample/Oversampler.h"

namespace spritz::dsp
{
/** Applies a saturation curve to a stereo signal without audible aliasing: an AntialiasedCurve
    between an oversampler's two halves. */
class Waveshaper
{
public:
    struct Options
    {
        int factor = 4;
        Oversampler::Filter filter = Oversampler::Filter::lowLatency;
        double sampleRate = 48000;
        int maxBlockSize = 512;
    };

    using Control = AntialiasedCurve::Control;

    /** Allocates. */
    void prepare (const Options&);
    void reset();

    /** Takes effect at once, so change it only while the output isn't heard. */
    void setCurve (Curve newCurve)      { curve.setCurve (newCurve); }

    void process (float* left, float* right, int numSamples, const Control&);

    /** Depends on the options only, not on the curve. */
    int latencySamples() const          { return oversampler.latencySamples(); }

private:
    Oversampler oversampler;
    AntialiasedCurve curve;
};
}
