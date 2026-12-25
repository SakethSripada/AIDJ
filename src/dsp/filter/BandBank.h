#pragma once

#include "dsp/core/Simd.h"
#include <array>
#include <span>

namespace spritz::dsp
{
/** Many narrow band-pass filters side by side, four of them at a time. Each is three equal
    sections in a row, so that a tone two bands away is some 35 dB softer. */
class BandBank
{
public:
    static constexpr int maxBands = 40, lanes = 4, maxGroups = maxBands / lanes;

    /** What the filters are, apart from what they remember, so that several signals can share it. */
    struct Design
    {
        int numBands = 0;
        std::array<Float4, maxGroups> c1, c2, c3, k;

        int numGroups() const                           { return (numBands + lanes - 1) / lanes; }

        /** Bands at equal distances in pitch between two centers. */
        void set (int count, double lowestHz, double highestHz, double sampleRate);
    };

    void reset()
    {
        for (auto& group : state)
            for (auto& s : group) s = { 0.0f, 0.0f };
    }

    /** One sample through the four filters of a group. */
    Float4 process (Float4 x, const Design& d, int group)
    {
        const auto g = (std::size_t) group;

        for (auto& s : state[g])
        {
            const Float4 v3 = x - s.second;
            const Float4 v1 = d.c1[g] * s.first + d.c2[g] * v3;
            const Float4 v2 = s.second + d.c2[g] * s.first + d.c3[g] * v3;
            s.first = v1 + v1 - s.first;
            s.second = v2 + v2 - s.second;
            x = d.k[g] * v1;
        }

        return x;
    }

private:
    struct Section { Float4 first, second; };
    std::array<std::array<Section, 3>, maxGroups> state;
};
}
