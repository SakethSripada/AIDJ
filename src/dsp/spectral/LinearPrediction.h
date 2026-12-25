#pragma once

#include "dsp/core/Double2.h"
#include <array>
#include <span>

namespace spritz::dsp
{
/** The shape of a throat and mouth, as the coefficients of a lattice filter. Any mixture of two
    shapes gives a filter that stays stable. */
struct MouthShape
{
    static constexpr std::size_t order = 24;
    std::array<double, order> reflections {};

    /** The shape that a windowed stretch of a voice was sung with, by linear prediction (autocorrelation and
        the recursion of Levinson and Durbin). Silence gives a neutral one. */
    static MouthShape of (std::span<const float> windowed, double sampleRate);
};

/** Sends sound through a mouth. */
class MouthFilter
{
public:
    void reset()                                        { past.fill ({}); }

    Double2 process (Double2 x, const MouthShape& shape)
    {
        for (std::size_t m = MouthShape::order; m-- > 0;)
        {
            const double k = shape.reflections[m];
            x = x - past[m] * k;
            past[m + 1] = past[m] + x * k;
        }

        past[0] = x;
        return x;
    }

private:
    std::array<Double2, MouthShape::order + 1> past {};
};
}
