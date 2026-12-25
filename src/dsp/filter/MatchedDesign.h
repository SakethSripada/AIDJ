#pragma once

#include "dsp/filter/AnalogPrototype.h"
#include "dsp/filter/StereoSection.h"

/** Digital filters whose magnitude follows the analog curve all the way up, with none of the
    squeezing toward Nyquist that the bilinear transform causes.

    The first section places the analog poles and zeros where impulse invariance puts them,
    which gets every resonance right. What remains is a smooth error that grows toward
    Nyquist. It comes from the images of the poles and zeros that sampling removes, and in
    p = sin²(w/2) a ratio of two quadratics follows it closely. Solving for the ratio at
    four frequencies is a 4x4 linear system, and any positive ratio of that form is the
    squared magnitude of a biquad: the correction section.

    There is no iteration, so this is cheap enough to follow automation and dynamics. */
namespace spritz::dsp
{
/** A quadratic in 1/z, held as the quantities that stay accurate at low frequencies. */
struct DigitalQuadratic
{
    double dc = 1, nyquist = 1;         // values at z = 1 and z = -1
    double difference = 1;              // first coefficient minus last
    double product = 0;                 // first coefficient times last

    /** p is sin² (w/2). */
    double magnitudeSquared (double p) const
    {
        return dc * dc * (1 - p) + nyquist * nyquist * p - 16.0 * product * p * (1 - p);
    }
};

struct MatchedSection
{
    struct Biquad
    {
        DigitalQuadratic numerator, denominator;
        double gain = 1;

        double magnitudeSquared (double p) const
        {
            return gain * gain * numerator.magnitudeSquared (p) / denominator.magnitudeSquared (p);
        }

        StereoSection::Coefficients coefficients() const;
    };

    Biquad main, correction;

    double magnitudeSquared (double radiansPerSample) const
    {
        const double s = std::sin (radiansPerSample * 0.5);
        return main.magnitudeSquared (s * s) * correction.magnitudeSquared (s * s);
    }
};

/** Real-time safe. The frequency must be between 0 and pi. In a chain of similar sections,
    numbering them makes their small errors alternate in sign instead of adding up. */
MatchedSection designMatched (const AnalogSection&, double radiansPerSample, int indexInChain = 0);

/** An all-pass with the analog phase at its center frequency. */
MatchedSection designAllPass (double q, double radiansPerSample);
}
