#pragma once

#include "FilterParameters.h"
#include "dsp/control/Lfo.h"
#include "dsp/control/TickSmoother.h"
#include "dsp/core/Double2.h"

namespace spritz::dsp::filter
{
inline constexpr int tickLength = 16;

/** Works out the cutoff for every sample from the knob, the played note, the envelope
    follower and the LFO. */
class CutoffModulator
{
public:
    void prepare (double sampleRate);
    void reset (const Values&);

    /** Once per block, before its first sample. */
    void beginBlock (const Transport&, const Values&);

    /** Returns false once it need not be called again until a parameter or the note changes. */
    bool beginTick (const Values&);
    void setNote (float pitch)                          { note = pitch; }

    /** At most the rest of a tick. The follower listens to the given audio. */
    void render (const Double2* listenTo, double* hz, int numSamples);

private:
    double sampleRate = 48000, highest = 20000;
    TickSmoother octave, envelopeAmount, lfoAmount;
    double envelope = 0, attack = 1, release = 1;
    double cycles = 0, cyclesPerSample = 0, lfoValue = 0, lfoSmoothing = 1;
    LfoSettings lfo;                                    // only its shape is used
    float note = 60;
    double lastHz = 1000;
    bool isStale = true;                                // lastHz must be worked out again
};
}
