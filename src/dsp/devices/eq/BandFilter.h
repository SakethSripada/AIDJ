#pragma once

#include "EqCurve.h"
#include "dsp/filter/MatchedDesign.h"

namespace spritz::dsp::eq
{
/** Coefficients are recalculated once per tick and move in a straight line in between. */
inline constexpr int tickLength = 16;

/** What can't change smoothly. A change here crossfades to a second filter. */
struct BandShape
{
    bool on = false;
    BandType type = BandType::bell;
    int slope = 1;
    ChannelMode channel = ChannelMode::stereo;

    bool operator== (const BandShape&) const = default;
};

/** One section whose coefficients ramp to each new target over a tick. */
class RampedSection
{
public:
    void reset()                                        { section.reset(); }
    void snap (const StereoSection::Coefficients&);
    void rampTo (const StereoSection::Coefficients&);

    /** At most tickLength samples, and not across the end of a tick. */
    void process (Double2* audio, int numSamples);

private:
    StereoSection section;
    StereoSection::Coefficients current, target, step;
    int remaining = 0;
    bool isIdentity = true;
};

/** The filter for one band at a fixed shape: up to eight sections with their corrections. */
class BandFilter
{
public:
    /** Clears the filter. The first design after this takes effect at once. */
    void start (const BandShape&);
    const BandShape& shape() const                      { return bandShape; }

    /** Called at the start of a tick when a value has changed. The type and slope in the
        settings are ignored in favor of the shape. */
    void design (BandSettings, double sampleRate);

    /** Filters the band's channel in place and leaves the other one alone. */
    void process (Double2* audio, int numSamples);

private:
    BandShape bandShape;
    std::array<RampedSection, 2 * maxSections> sections;
    int numSections = 0;
    bool snapNext = true;

    void setSection (int index, const StereoSection::Coefficients&);
};
}
