#include "LinearPrediction.h"
#include "dsp/core/Math.h"

namespace spritz::dsp
{
MouthShape MouthShape::of (std::span<const float> x, double sampleRate)
{
    std::array<double, order + 1> r {};

    for (std::size_t lag = 0; lag <= order; ++lag)
        for (std::size_t i = lag; i < x.size(); ++i)
            r[lag] += (double) x[i] * x[i - lag];

    MouthShape shape;
    if (r[0] < 1.0e-9) return shape;

    // A little noise below the voice, and resonances that are at least 40 Hz wide, so that the filter follows
    // the mouth and not the single harmonics of a high voice.
    r[0] *= 1.0001;
    for (std::size_t lag = 1; lag <= order; ++lag)
    {
        const double turn = twoPi * 40.0 * (double) lag / sampleRate;
        r[lag] *= std::exp (-0.5 * turn * turn);
    }

    std::array<double, order + 1> a {}, before {};
    a[0] = 1;
    double error = r[0];

    for (std::size_t m = 1; m <= order; ++m)
    {
        double sum = r[m];
        for (std::size_t i = 1; i < m; ++i) sum += a[i] * r[m - i];

        const double k = -sum / error;
        shape.reflections[m - 1] = std::clamp (k, -0.9999, 0.9999);
        before = a;
        for (std::size_t i = 1; i < m; ++i) a[i] = before[i] + k * before[m - i];
        a[m] = k;
        error *= 1.0 - k * k;
        if (error <= r[0] * 1.0e-9) break;
    }

    return shape;
}
}
