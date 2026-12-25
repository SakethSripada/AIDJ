#pragma once

#include "dsp/nonlinear/Curves.h"
#include <array>
#include <vector>

namespace spritz::dsp
{
/** Applies a saturation curve to a stereo signal that is already oversampled, with first-order
    antiderivative antialiasing above a factor of 1. Waveshaper adds the oversampling.

    Computes curve (x + bias) - curve (bias), so silence stays silent whatever the bias. */
class AntialiasedCurve
{
public:
    /** One value per sample before oversampling. Set isConstant when none of them changes in the block. */
    struct Control
    {
        const float* bias;
        const float* shape;         // see withCurve()
        bool isConstant;
    };

    /** Allocates. The block size is counted before oversampling. */
    void prepare (int factor, int maxBlockSize);
    void reset();

    /** Takes effect at once, so change it only while the output isn't heard. */
    void setCurve (Curve newCurve)      { curve = newCurve; }

    /** Edits numSamples * factor samples in place. */
    void process (float* const* signals, int numSamples, const Control&);

    /** In oversampled samples. */
    static int delayOf (int factor);

private:
    struct Channel
    {
        std::vector<float> shaped;      // history followed by the current block
        double previous = 0;            // last input to the curve
    };

    void shape (const float* input, float* output, int numSamples, Channel&, float bias, float shape);

    int factor = 1;
    std::array<Channel, 2> channels;
    std::vector<double> inputs, integrals;              // the previous sample, then the current block
    Curve curve = Curve::tanh;
};
}
