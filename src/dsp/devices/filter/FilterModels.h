#pragma once

#include "FilterParameters.h"
#include "dsp/control/TickSmoother.h"
#include "dsp/delay/DelayLine.h"
#include "dsp/filter/StereoLadder.h"
#include "dsp/filter/StereoSection.h"

/** The four kinds of filter. All but the first expect a DriveStage in front. Each works in ticks: beginTick() reads the parameters, then
    process() is called once for every sample with the cutoff for that sample. Once beginTick()
    has returned false it need not be called again until a parameter changes. */
namespace spritz::dsp::filter
{
/** Two trapezoidal state-variable sections. Linear until driven, or until a strong
    resonance builds up well past full scale. */
class StateVariableModel
{
public:
    void prepare (double sampleRate, int samplesPerTick);
    void reset (const Values&);
    bool beginTick (const Values&);
    Double2 process (Double2 x, double hz);
    void process (Double2* audio, const double* hz, int numSamples);

private:
    struct Section
    {
        TickSmoother damping, high, band, low;
        Double2 s1, s2;
    };

    std::array<Section, 2> sections;
    TickSmoother steepness, limit;                      // limit is 1 / the level where the band saturates
    double inverseRate = 1, lastHz = 0, g = 0;

    template <typename Action> void forEachValue (const Values&, Action&&);
};

class LadderModel
{
public:
    static constexpr bool interpolatesCutoff = true;

    void prepare (double sampleRate, int samplesPerTick);
    void reset (const Values&);
    bool beginTick (const Values&);
    Double2 process (Double2 x, double hz);

private:
    StereoLadder ladder;
    std::array<TickSmoother, 5> weights;
    TickSmoother feedback, inputGain, outputGain;
    double inverseRate = 1, lastHz = 0, g = 0;

    template <typename Action> void forEachValue (const Values&, Action&&);
};

/** A tuned feedback delay with saturation and a low-pass in the loop. */
class CombModel
{
public:
    static constexpr bool interpolatesCutoff = true;

    void prepare (double sampleRate, int samplesPerTick);
    void reset (const Values&);
    bool beginTick (const Values&);
    Double2 process (Double2 x, double hz);

    /** The time to fall by 100 dB, up to 30 seconds. */
    double tailSeconds() const;

private:
    std::array<DelayLine, 2> lines;
    TickSmoother feedback, period, damping, loopDelay, outputGain;
    Double2 damped;
    double rate = 48000, lastHz = 1000;

    template <typename Action> void forEachValue (const Values&, Action&&);
};

/** Three parallel band-passes at the resonances of a sung vowel. */
class FormantModel
{
public:
    /** Its resonances are too broad for a half-sample step to matter, and costly to move. */
    static constexpr bool interpolatesCutoff = false;

    void prepare (double sampleRate, int samplesPerTick);
    void reset (const Values&);
    bool beginTick (const Values&);
    Double2 process (Double2 x, double hz);

private:
    struct Formant
    {
        TickSmoother octave, gain;                      // octave is relative to the cutoff
        double ratio = 1;
        StereoSection section;
        StereoSection::Coefficients coefficients;
    };

    std::array<Formant, 3> formants;
    TickSmoother damping, outputGain;
    double inverseRate = 1, lastHz = 0;

    template <typename Action> void forEachValue (const Values&, Action&&);
};
}
