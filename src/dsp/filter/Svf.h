#pragma once

#include "dsp/core/Math.h"

namespace spritz::dsp
{
/** A trapezoidal state-variable filter. It stays stable while its coefficients are
    modulated at audio rate, which direct-form biquads don't. */
class Svf
{
public:
    struct Coefficients
    {
        double c1 = 1, c2 = 0, c3 = 0, k = 1;
        double high = 0, band = 0, low = 1;             // output mix

        /** q is the resonance at the cutoff; 0.7071 is flat. */
        static Coefficients design (double hz, double q, double sampleRate)
        {
            Coefficients c;
            const double g = std::tan (pi * std::clamp (hz, 1.0, sampleRate * 0.49) / sampleRate);
            c.k = 1.0 / q;
            c.c1 = 1.0 / (1.0 + g * (g + c.k));
            c.c2 = g * c.c1;
            c.c3 = g * c.c2;
            return c;
        }

        static Coefficients lowPass  (double hz, double q, double rate) { return design (hz, q, rate).mix (0, 0, 1); }
        static Coefficients highPass (double hz, double q, double rate) { return design (hz, q, rate).mix (1, 0, 0); }

        /** Unity gain at the center. */
        static Coefficients bandPass (double hz, double q, double rate) { return design (hz, q, rate).mix (0, 1.0 / q, 0); }

        Coefficients mix (double h, double b, double l) const
        {
            auto c = *this;
            c.high = h; c.band = b; c.low = l;
            return c;
        }
    };

    void reset()    { s1 = s2 = 0; }

    double process (double x, const Coefficients& c)
    {
        const double v3 = x - s2;
        const double v1 = c.c1 * s1 + c.c2 * v3;
        const double v2 = s2 + c.c2 * s1 + c.c3 * v3;
        s1 = 2.0 * v1 - s1;
        s2 = 2.0 * v2 - s2;
        return c.high * (x - c.k * v1 - v2) + c.band * v1 + c.low * v2;
    }

private:
    double s1 = 0, s2 = 0;
};
}
