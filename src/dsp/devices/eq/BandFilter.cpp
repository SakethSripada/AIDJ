#include "BandFilter.h"

namespace spritz::dsp::eq
{
namespace
{
/** Corrections this close to doing nothing (0.0001 dB) aren't worth running. */
bool isNegligible (const StereoSection::Coefficients& c)
{
    constexpr double tolerance = 1.0e-5;
    return std::abs (c.direct - 1) < tolerance && std::abs (c.c1) < tolerance && std::abs (c.c2) < tolerance;
}
}

void RampedSection::snap (const StereoSection::Coefficients& c)
{
    current = target = c;
    remaining = 0;
    isIdentity = isNegligible (c);
}

void RampedSection::rampTo (const StereoSection::Coefficients& c)
{
    // An idle section has no state worth keeping. Fade its effect in from nothing.
    if (isIdentity)
    {
        if (isNegligible (c))
        {
            snap (c);
            return;
        }

        section.reset();
        current = { c.a, c.b1, c.b2, 1, 0, 0 };
        isIdentity = false;
    }

    target = c;
    step = (target + current.scaled (-1.0)).scaled (1.0 / tickLength);
    remaining = tickLength;
}

void RampedSection::process (Double2* audio, int numSamples)
{
    if (isIdentity)
        return;

    if (remaining == 0)
    {
        section.process (audio, numSamples, current);
        return;
    }

    for (int i = 0; i < numSamples; ++i)
    {
        current = current + step;
        audio[i] = section.process (audio[i], current);
    }

    remaining -= numSamples;

    if (remaining == 0)
    {
        current = target;
        isIdentity = isNegligible (current);
    }
}

void BandFilter::start (const BandShape& newShape)
{
    bandShape = newShape;
    numSections = 0;
    snapNext = true;

    for (auto& s : sections)
        s.reset();
}

void BandFilter::setSection (int index, const StereoSection::Coefficients& c)
{
    auto& section = sections[(std::size_t) index];

    if (snapNext)
        section.snap (c);
    else
        section.rampTo (c);
}

void BandFilter::design (BandSettings settings, double sampleRate)
{
    if (! bandShape.on)
        return;

    settings.type = bandShape.type;
    settings.slope = bandShape.slope;
    const auto curve = makeCurve (settings, sampleRate);
    const double w = twoPi * curve.hz / sampleRate;

    if (bandShape.type == BandType::allPass)
    {
        setSection (0, designAllPass (settings.q, w).main.coefficients());
        numSections = 1;
    }
    else
    {
        for (int i = 0; i < curve.numSections; ++i)
        {
            const auto matched = designMatched (curve.sections[(std::size_t) i], w, i);
            setSection (2 * i, matched.main.coefficients());
            setSection (2 * i + 1, matched.correction.coefficients());
        }

        numSections = 2 * curve.numSections;
    }

    snapNext = false;
}

void BandFilter::process (Double2* audio, int numSamples)
{
    if (! bandShape.on)
        return;

    const auto run = [&] (Double2* samples)
    {
        for (int i = 0; i < numSections; ++i)
            sections[(std::size_t) i].process (samples, numSamples);
    };

    if (bandShape.channel == ChannelMode::stereo)
    {
        run (audio);
        return;
    }

    const bool rotates = bandShape.channel == ChannelMode::mid || bandShape.channel == ChannelMode::side;
    const bool usesFirst = bandShape.channel == ChannelMode::left || bandShape.channel == ChannelMode::mid;
    std::array<Double2, tickLength> untouched, filtered;

    for (int i = 0; i < numSamples; ++i)
        untouched[(std::size_t) i] = filtered[(std::size_t) i] = rotates ? rotateMidSide (audio[i]) : audio[i];

    run (filtered.data());

    for (int i = 0; i < numSamples; ++i)
    {
        const auto a = untouched[(std::size_t) i], b = filtered[(std::size_t) i];
        const Double2 joined = usesFirst ? Double2 (b.first(), a.second()) : Double2 (a.first(), b.second());
        audio[i] = rotates ? rotateMidSide (joined) : joined;
    }
}
}
