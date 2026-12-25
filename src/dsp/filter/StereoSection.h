#pragma once

#include "dsp/core/Double2.h"
#include <cmath>

namespace spritz::dsp
{
/** The state-variable filter of Svf.h for two channels, written as a state-space update.

    Folding the filter's internal steps into six coefficients halves the longest chain of
    dependent operations, which is what limits the speed of a recursive filter. */
class StereoSection
{
public:
    struct Coefficients
    {
        double a = -1, b1 = 0, b2 = 0;                  // state update
        double direct = 1, c1 = 0, c2 = 0;              // output

        /** g is tan (pi f / rate) and k is 1/Q. The output mixes the three filter outputs. */
        static Coefficients fromSvf (double g, double k, double high, double band, double low)
        {
            const double s1 = 1.0 / (1.0 + g * (g + k)), s2 = g * s1, s3 = g * s2;
            const double onBand = band - k * high, onLow = low - high;
            return { 2.0 * s1 - 1.0, 2.0 * s2, 2.0 * s3,
                     high + onBand * s2 + onLow * s3,
                     onBand * s1 + onLow * s2,
                     onLow * (1.0 - s3) - onBand * s2 };
        }

        Coefficients operator+ (const Coefficients& o) const
        {
            return { a + o.a, b1 + o.b1, b2 + o.b2, direct + o.direct, c1 + o.c1, c2 + o.c2 };
        }

        Coefficients scaled (double x) const
        {
            return { a * x, b1 * x, b2 * x, direct * x, c1 * x, c2 * x };
        }
    };

    void reset()                                        { s1 = s2 = Double2(); }

    Double2 process (Double2 x, const Coefficients& c)
    {
        const Double2 y = s1 * c.c1 + (s2 * c.c2 + x * c.direct);
        const Double2 next1 = s1 * c.a + (x - s2) * c.b1;
        s2 = s2 + (s1 * c.b1 + (x - s2) * c.b2);
        s1 = next1;
        return y;
    }

    void process (Double2* audio, int numSamples, const Coefficients& c)
    {
        const Double2 a = c.a, b1 = c.b1, b2 = c.b2, keep2 = 1.0 - c.b2;
        const Double2 direct = c.direct, c1 = c.c1, c2 = c.c2;
        Double2 z1 = s1, z2 = s2;

        for (int i = 0; i < numSamples; ++i)
        {
            const Double2 x = audio[i], feed1 = x * b1, feed2 = x * b2;
            audio[i] = x * direct + (z1 * c1 + z2 * c2);
            const Double2 next1 = z1 * a + (feed1 - z2 * b1);
            z2 = z2 * keep2 + (feed2 + z1 * b1);
            z1 = next1;
        }

        s1 = z1;
        s2 = z2;
    }

private:
    Double2 s1, s2;
};
}
