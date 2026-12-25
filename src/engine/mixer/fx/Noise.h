#pragma once

#include "dsp/filter/StereoSection.h"
#include "engine/mixer/fx/Insert.h"

namespace spritz::engine::mix
{
/** Noise through a band that opens as the amount rises, for risers and sweeps. Each frame of the set has
    its own noise, so that a render is the same wherever it begins. */
class Noise
{
public:
    enum Setting { tone, sweep, pump };

    Noise (double sampleRate, std::uint64_t seed);

    bool isWanted (const FxInput& in) const     { return ! isSilent (in.amount); }
    void addTo (StereoBlock&, const FxInput&);

private:
    double sampleRate;
    std::uint64_t seed;
    dsp::StereoSection band, floor;
    dsp::StereoSection::Coefficients shape, floorShape;
    float level = 0;
    Frame expected = -1;                        // where it goes on without a gap
};
}
