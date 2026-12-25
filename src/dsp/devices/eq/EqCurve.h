#pragma once

#include "EqTypes.h"
#include "dsp/filter/AnalogPrototype.h"
#include <array>
#include <span>

namespace spritz::dsp::eq
{
inline constexpr int maxSections = 8;

/** The analog filter a band aims for. The audio path, the linear-phase design and the
    display all start from this, so they can't disagree. */
struct BandCurve
{
    std::array<AnalogSection, maxSections> sections;
    int numSections = 0;
    double hz = 1000;

    double magnitudeSquared (double frequency) const
    {
        double product = 1;

        for (int i = 0; i < numSections; ++i)
            product *= sections[(std::size_t) i].magnitudeSquared (frequency / hz);

        return product;
    }
};

/** Ignores the on switch, dynamics and channel. An all-pass has no sections: its magnitude is 1. */
BandCurve makeCurve (const BandSettings&, double sampleRate);

/** The highest frequency a band can sit at. */
double highestFrequency (double sampleRate);

/** The static response in dB of every band that is on, as heard by a signal in the given
    channel: stereo counts only stereo bands, mid counts stereo and mid bands, and so on.
    Pass a single band to draw its own curve. Pure, for any thread. */
void responseDb (std::span<const BandSettings>, double sampleRate, ChannelMode heardIn,
                 std::span<const float> frequencies, std::span<float> decibels);
}
