#pragma once

#include "dsp/control/Smoother.h"
#include "dsp/delay/BlockDelay.h"
#include "dsp/devices/saturator/SaturatorParameters.h"
#include "dsp/filter/LinkwitzRiley.h"
#include "dsp/filter/Shelf.h"
#include "dsp/nonlinear/Waveshaper.h"

namespace spritz::dsp
{
/** The saturator's signal path in one configuration:

        split into bands -> tilt -> drive -> curve -> undo tilt -> level -> add the clean bands

    Changing the configuration would click, so the device keeps two engines and crossfades.
    The latency is the same in every configuration. */
class SaturatorEngine
{
public:
    static constexpr int maxChunk = 256;

    struct Configuration
    {
        SaturatorParameters::Curve curve = SaturatorParameters::tanh;
        bool usesFinerPath = false;
        bool splitsLows = false, splitsHighs = false;

        bool operator== (const Configuration&) const = default;
    };

    /** Parameter values in their own units. */
    using Values = std::array<float, SaturatorParameters::count>;

    /** finerFactor is used by configurations that ask for it. Allocates. */
    void prepare (double sampleRate, int factor, int finerFactor, Oversampler::Filter);

    /** Clears all state and jumps to the given values. */
    void start (const Configuration&, const Values&);

    void setValues (const Values&);
    void process (float* left, float* right, int numSamples);

    const Configuration& configuration() const  { return config; }
    int latencySamples() const                  { return latency; }

private:
    using Ramp = std::array<float, maxChunk>;

    /** The curve at one oversampling factor, and a route with the same phase shift around it. */
    struct Path
    {
        void prepare (double rate, int factor, Oversampler::Filter);
        void reset();
        void processClean (float* left, float* right, int numSamples);

        Waveshaper shaper;
        Oversampler cleanFilter;
        BlockDelay cleanDelay;
        bool isPureDelay = false;
        int silentSamples = 0;
    };

    struct Channel
    {
        LinkwitzRiley lowSplit, highSplit, lowsPhase;
        Shelf tiltIn, tiltOut, emphasisIn, emphasisOut, tapeLoss;
        Svf headBump;
        double offset = 0;              // slow average of an asymmetrical curve's output
    };

    float levelCompensationDb (const Values&) const;
    void splitBands (float* const* band, float* const* rest, int numSamples);
    void shapeInput (float* const* band, int numSamples);
    void shapeOutput (float* const* band, int numSamples);

    double sampleRate = 48000, offsetCoefficient = 0, envelopeAttack = 1, envelopeRelease = 1;
    int latency = 0;
    Configuration config;
    std::array<Path, 2> paths;          // the usual one, then the finer one
    std::array<BlockDelay, 2> alignment;
    std::array<Channel, 2> channels;

    LinearSmoother drive, level, ceiling, bias, shape, tone, mix;
    FrequencySmoother lowHz, highHz;
    LinkwitzRiley::Coefficients lowSplit, highSplit;
    double tiltCenter = 0.1;
    Shelf::Settings emphasis, deemphasis, tapeLoss;
    Svf::Coefficients headBump;
    bool isTilted = false;
    double envelope = 0;
    Ramp ceilingRamp, biasRamp, shapeRamp, envelopeRamp, tiltRamp;
};
}
