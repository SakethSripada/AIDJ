#include "CutoffModulator.h"
#include "dsp/control/Lfo.h"
#include "dsp/core/FastMath.h"

namespace spritz::dsp::filter
{
namespace
{
constexpr double knobSeconds = 0.006;
constexpr double lfoSmoothingSeconds = 0.002;           // rounds the corners of ramps and squares
constexpr double lowest = 8.0;

double octaveOf (const Values& v, float note)
{
    return std::log2 (v[Parameter::cutoff]) + v[Parameter::keyTrack] * 0.01 * (note - 60.0) / 12.0;
}

LfoShape shapeOf (const Values& v)
{
    static constexpr LfoShape shapes[] { LfoShape::sine, LfoShape::triangle, LfoShape::sawUp, LfoShape::sawDown,
                                         LfoShape::square, LfoShape::sampleAndHold };
    return shapes[v.choice<std::size_t> (Parameter::lfoShape)];
}
}

void CutoffModulator::prepare (double newRate)
{
    sampleRate = newRate;
    highest = 0.49 * sampleRate;

    for (auto* s : { &octave, &envelopeAmount, &lfoAmount })
        s->prepare (sampleRate, tickLength, knobSeconds);

    lfoSmoothing = onePoleCoefficient (lfoSmoothingSeconds, sampleRate);
}

void CutoffModulator::reset (const Values& v)
{
    note = 60;
    octave.snap (octaveOf (v, note));
    envelopeAmount.snap (v[Parameter::envelopeAmount] / 12.0);
    lfoAmount.snap (v[Parameter::lfoAmount] / 12.0);
    envelope = cycles = 0;
    lfo.shape = shapeOf (v);
    lfoValue = Lfo::shapeAt (lfo, 0, 0);
    isStale = true;
}

void CutoffModulator::beginBlock (const Transport& transport, const Values& v)
{
    if (! v.isOn (Parameter::lfoSync))
    {
        cyclesPerSample = v[Parameter::lfoRate] / sampleRate;
        return;
    }

    const double division = LfoLength::beats (v.choice<int> (Parameter::lfoDivision));
    cyclesPerSample = transport.beatsPerMinute / (60.0 * sampleRate * division);

    if (transport.isPlaying)
        cycles = transport.beatPosition / division;
}

bool CutoffModulator::beginTick (const Values& v)
{
    octave.beginTick (octaveOf (v, note));
    envelopeAmount.beginTick (v[Parameter::envelopeAmount] / 12.0);
    lfoAmount.beginTick (v[Parameter::lfoAmount] / 12.0);
    attack = onePoleCoefficient (v[Parameter::envelopeAttack] * 0.001, sampleRate);
    release = onePoleCoefficient (v[Parameter::envelopeRelease] * 0.001, sampleRate);
    lfo.shape = shapeOf (v);
    isStale = true;
    return octave.isMoving() || envelopeAmount.isMoving() || lfoAmount.isMoving();
}

void CutoffModulator::render (const Double2* listenTo, double* hz, int numSamples)
{
    const bool usesLfo = lfoAmount.isMoving() || lfoAmount.value() != 0;
    const bool isStill = ! usesLfo && ! octave.isMoving() && ! envelopeAmount.isMoving() && envelopeAmount.value() == 0;

    for (int i = 0; i < numSamples; ++i)
    {
        const Double2 level = abs (listenTo[i]);
        const double peak = std::max (level.first(), level.second());
        envelope += (peak - envelope) * (peak > envelope ? attack : release);

        if (isStill && ! isStale)
        {
            hz[i] = lastHz;
            continue;
        }

        double octaves = octave.next() + envelopeAmount.next() * std::min (envelope, 1.0);

        if (usesLfo)
        {
            lfoValue += (Lfo::shapeAt (lfo, cycles + i * cyclesPerSample, 0) - lfoValue) * lfoSmoothing;
            octaves += lfoAmount.next() * lfoValue;
        }

        hz[i] = lastHz = std::clamp (fastExp2 (octaves), lowest, highest);
        isStale = false;
    }

    cycles += numSamples * cyclesPerSample;
}
}
