#include "BandBank.h"
#include "dsp/core/Math.h"

namespace spritz::dsp
{
void BandBank::Design::set (int count, double lowestHz, double highestHz, double sampleRate)
{
    numBands = count;
    const double spacing = std::log2 (highestHz / lowestHz) / std::max (1, count - 1);

    // Three sections of 12 dB each, two bands away. In between, neighbors meet at about -9 dB.
    const double quality = 3.85 / (std::exp2 (2.0 * spacing) - std::exp2 (-2.0 * spacing)), damping = 1.0 / quality;

    for (int group = 0; group < maxGroups; ++group)
    {
        std::array<float, 4> a {}, b {}, c {}, d {};

        for (int lane = 0; lane < lanes; ++lane)
        {
            const int band = group * lanes + lane;
            if (band >= count) continue;

            const double hertz = std::min (0.47 * sampleRate, lowestHz * std::exp2 (spacing * band));
            const double g = std::tan (pi * hertz / sampleRate), first = 1.0 / (1.0 + g * (g + damping));
            const auto n = (std::size_t) lane;
            a[n] = (float) first;
            b[n] = (float) (g * first);
            c[n] = (float) (g * g * first);
            d[n] = (float) damping;
        }

        const auto i = (std::size_t) group;
        c1[i] = Float4::load (a.data());
        c2[i] = Float4::load (b.data());
        c3[i] = Float4::load (c.data());
        k[i] = Float4::load (d.data());
    }
}
}
