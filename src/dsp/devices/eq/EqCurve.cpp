#include "EqCurve.h"
#include <cassert>

namespace spritz::dsp::eq
{
namespace
{
/** Butterworth sections. The user's Q scales the most resonant one, so 0.7071 is flat at any slope. */
void addCut (BandCurve& curve, int decibelsPerOctave, double q, bool isLowPass)
{
    const int order = decibelsPerOctave / 6;
    const auto add = [&] (const AnalogSection& s) { curve.sections[(std::size_t) curve.numSections++] = s; };

    if (order % 2 != 0)
        add (isLowPass ? AnalogSection::onePoleLowPass() : AnalogSection::onePoleHighPass());

    const int pairs = order / 2;

    for (int i = 0; i < pairs; ++i)
    {
        const double angle = order % 2 == 0 ? pi * (2 * i + 1) / (2.0 * order) : pi * (i + 1) / order;
        double sectionQ = 1.0 / (2.0 * std::cos (angle));

        if (i == pairs - 1)
            sectionQ *= q * std::numbers::sqrt2;

        add (isLowPass ? AnalogSection::lowPass (sectionQ) : AnalogSection::highPass (sectionQ));
    }
}
}

double highestFrequency (double sampleRate)     { return 0.49 * sampleRate; }

BandCurve makeCurve (const BandSettings& s, double sampleRate)
{
    BandCurve curve;
    curve.hz = std::min (s.hz, highestFrequency (sampleRate));
    const auto single = [&] (const AnalogSection& section)
    {
        curve.sections[0] = section;
        curve.numSections = 1;
    };

    switch (s.type)
    {
        case BandType::bell:        single (AnalogSection::bell (s.gainDb, s.q)); break;
        case BandType::lowShelf:    single (AnalogSection::lowShelf (s.gainDb, s.q)); break;
        case BandType::highShelf:   single (AnalogSection::highShelf (s.gainDb, s.q)); break;
        case BandType::tilt:        single (AnalogSection::tilt (s.gainDb, s.q)); break;
        case BandType::notch:       single (AnalogSection::notch (s.q)); break;
        case BandType::bandPass:    single (AnalogSection::bandPass (s.q)); break;
        case BandType::lowCut:      addCut (curve, slopes[s.slope], s.q, false); break;
        case BandType::highCut:     addCut (curve, slopes[s.slope], s.q, true); break;
        case BandType::allPass:     break;
    }

    return curve;
}

void responseDb (std::span<const BandSettings> bands, double sampleRate, ChannelMode heardIn,
                 std::span<const float> frequencies, std::span<float> decibels)
{
    assert (frequencies.size() == decibels.size());
    std::fill (decibels.begin(), decibels.end(), 0.0f);

    for (const auto& band : bands)
    {
        if (! band.on || (band.channel != ChannelMode::stereo && band.channel != heardIn))
            continue;

        const auto curve = makeCurve (band, sampleRate);

        for (std::size_t i = 0; i < frequencies.size(); ++i)
            decibels[i] += (float) (10.0 * std::log10 (std::max (1.0e-30, curve.magnitudeSquared (frequencies[i]))));
    }
}
}
