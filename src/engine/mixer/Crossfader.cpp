#include "engine/mixer/Crossfader.h"
#include "dsp/core/Math.h"

namespace spritz::engine::mix
{
Crossfader::Sides Crossfader::gains (float position, float curve, float likeness)
{
    const float x = std::clamp (0.5f * (position + 1.0f), 0.0f, 1.0f);
    const float t = std::clamp ((x - deadZone) / (1.0f - 2.0f * deadZone), 0.0f, 1.0f);

    Sides blend { t == 1.0f ? 0.0f : std::cos (t * (float) (dsp::pi * 0.5)), t == 0.0f ? 0.0f : std::sin (t * (float) (dsp::pi * 0.5)) };
    const float even = 1.0f / std::sqrt (1.0f + 2.0f * likeness * blend.left * blend.right);
    blend = { blend.left * even, blend.right * even };

    // Each side is fully open up to the middle, and then goes away as in the blend.
    const auto half = [] (float u) { return u >= 1.0f ? 0.0f : u <= 0.0f ? 1.0f : std::cos (u * (float) (dsp::pi * 0.5)); };
    const Sides open { half (2.0f * t - 1.0f), half (1.0f - 2.0f * t) };

    // Each side is fully open until just before its closed end.
    const Sides cut { std::clamp ((1.0f - deadZone - x) / deadZone, 0.0f, 1.0f), std::clamp ((x - deadZone) / deadZone, 0.0f, 1.0f) };
    if (curve <= 0.5f) return { std::lerp (blend.left, open.left, 2.0f * curve), std::lerp (blend.right, open.right, 2.0f * curve) };
    return { std::lerp (open.left, cut.left, 2.0f * curve - 1.0f), std::lerp (open.right, cut.right, 2.0f * curve - 1.0f) };
}

void Crossfader::prepare (double sampleRate)
{
    forget = dsp::onePoleCoefficient (0.2, sampleRate / quantum);
    reset();
}

void Crossfader::reset()
{
    leftPower = rightPower = common = 0;
    likeness = 0;
    isFresh = true;
}

void Crossfader::begin (Ramp position, Ramp curve)
{
    before = isFresh ? gains (position.start, curve.start, likeness) : after;
    after = gains (position.end, curve.end, likeness);
    isFresh = false;

    // Comparing is only of use while both can be heard and the shape makes a difference.
    isBetween = after.left > 0 && after.right > 0 && curve.end < 1;
    isHeard = {};
}

Ramp Crossfader::gainFor (Ramp side) const
{
    const auto gain = [] (const Sides& g, float s) { return 1.0f + std::abs (s) * ((s < 0 ? g.left : g.right) - 1.0f); };
    return { gain (before, side.start), gain (after, side.end) };
}

void Crossfader::listen (const StereoBlock& sound, float fader, float side)
{
    if (! isBetween || side == 0 || fader == 0)
        return;

    const std::size_t s = side < 0 ? 0 : 1;
    if (! std::exchange (isHeard[s], true)) clear (sums[s]);
    add (sums[s], sound, { fader, fader });
}

void Crossfader::finish()
{
    if (! isBetween || ! isHeard[0] || ! isHeard[1])
    {
        likeness -= (float) forget * likeness;
        leftPower = rightPower = common = 0;
        return;
    }

    float both = 0;
    for (std::size_t c = 0; c < 2; ++c)
        for (std::size_t n = 0; n < (std::size_t) quantum; ++n)
            both += sums[0].channels[c][n] * sums[1].channels[c][n];

    leftPower += forget * (energyOf (sums[0]) - leftPower);
    rightPower += forget * (energyOf (sums[1]) - rightPower);
    common += forget * (both - common);

    // Kicks that fall together make different tracks somewhat alike, which must not count.
    const double alike = common / std::sqrt (std::max (leftPower * rightPower, 1.0e-12));
    const auto t = (float) std::clamp ((alike - 0.7) / 0.25, 0.0, 1.0);
    likeness += (float) forget * (t * t * (3.0f - 2.0f * t) - likeness);
}
}
