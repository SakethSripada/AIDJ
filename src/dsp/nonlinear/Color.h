#pragma once

#include "dsp/control/Smoother.h"
#include "dsp/delay/BlockDelay.h"
#include "dsp/filter/DcBlocker.h"
#include "dsp/filter/StereoSection.h"
#include "dsp/nonlinear/IronCore.h"
#include "dsp/nonlinear/SoftSaturator.h"
#include "dsp/nonlinear/Waveshaper.h"

namespace spritz::dsp
{
/** The sound of a circuit around another effect, such as a compressor or an equalizer. A tone at
    -18 dBFS keeps its level at any drive, so more drive adds harmonics rather than loudness. Iron
    keeps it to within a decibel from 50 Hz up, and bright does for what it colors: up to an
    octave and a half below that, a hard drive takes away up to 4 dB.

    The delay is the same for every type. Off gives back the input, delayed, bit for bit. */
class Color
{
public:
    enum class Type
    {
        off,
        tube,           // uneven halves: mostly the second harmonic
        diode,          // mostly the third, with a little of the second
        bright,         // only what is above about 2.5 kHz
        iron            // a transformer: the lower the note, the more
    };

    struct Options
    {
        double sampleRate = 48000;
        int factor = 4;                                 // of oversampling
    };

    static constexpr float lowestDriveDb = -24.0f, highestDriveDb = 36.0f;

    /** Allocates. */
    void prepare (const Options&);
    void reset();

    /** Fades out and in again around a change. */
    void setType (Type newType)                         { wanted = newType; }
    void setDriveDb (float);

    void process (float* left, float* right, int numSamples);
    int latencySamples() const                          { return shaper.latencySamples(); }

private:
    static constexpr int maxChunk = 64;
    using Ramp = std::array<float, maxChunk>;

    void adoptType();
    void updateGains();
    void processChunk (float* const* audio, int numSamples);
    void shape (float* const* audio, int numSamples);
    void shapeOversampled (float* const* audio, const Ramp& gains, const Ramp& makeups, int numSamples);
    Double2 brighten (Double2 x, double drive, double level);

    Type type = Type::off, wanted = Type::off;
    float driveDb = 0;
    int samplesToSettle = 0;                            // before a new type fades in
    LinearSmoother gain, makeup, amount;
    Waveshaper shaper;
    Oversampler oversampler;                            // for the types that are more than a curve
    IronCore iron;
    StereoSection highPass;
    StereoSection::Coefficients highPassShape;
    SoftSaturator saturator;
    Double2 lastHigh;
    std::array<Double2, 4> innerDelay;                  // as long as the shaper's own delay
    std::size_t innerPosition = 0;
    BlockDelay dry;
    std::array<DcBlocker<double>, 2> blockers;
};
}
