#pragma once

#include "ShifterParameters.h"
#include "dsp/control/Bypass.h"
#include "dsp/control/DryWet.h"
#include "dsp/delay/DelayTime.h"
#include "dsp/delay/SincDelayLine.h"
#include "dsp/filter/BandLimiter.h"
#include "dsp/filter/DcBlocker.h"
#include "dsp/filter/HilbertPair.h"
#include "dsp/nonlinear/LoopSaturator.h"
#include "dsp/nonlinear/SoftSaturator.h"
#include "dsp/resample/Oversampler.h"

namespace spritz::dsp
{
/** Moves all frequencies by the same amount, which breaks up what made them harmonic, or
    multiplies the sound with a tone.

    Runs at twice the sample rate, so that what is moved past the top disappears instead of
    coming back down. The sound turns its phase on the way, so blending it with the original
    leaves notches that wander at the speed of the shift. */
class ShifterDevice final : public Processor
{
public:
    static std::unique_ptr<Processor> create()                      { return std::make_unique<ShifterDevice>(); }
    ShifterDevice();

    std::string_view id() const override                            { return "shifter"; }
    std::string_view name() const override                          { return "Shifter"; }
    bool takesNotes() const override                                { return true; }
    std::span<const ParameterInfo> parameters() const override      { return shifter::table; }

    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override                             { return oversampler.latencySamples(); }
    double tailSeconds() const override;

private:
    /** Short enough for the shortest feedback. */
    static constexpr int tickLength = 8;

    struct Channel
    {
        SincDelayLine line;
        LoopSaturator saturator;
        DcBlocker<double> blocker;
        HilbertPair pair;
    };

    double wantedHertz() const;
    double mostGain() const;
    double loopGain() const;
    void updateDelay (const Transport&);
    void beginTick();
    void processChunk (float* left, float* right, int numSamples);
    void shiftSamples (const Oversampler::Buffer&);

    std::array<float, shifter::numParameters> values {};
    double sampleRate = 48000, lastTempo = 120;
    double turns = 0, lfoCycles = 0, step = 0;              // the carrier's place, and turns per oversampled sample
    float note = -1;                                        // none yet
    int within = 0;
    bool isFresh = true;

    Oversampler oversampler;
    std::array<Channel, 2> channels;
    SoftSaturator tube;
    DelayTime delayTime;
    SoftSmoother hertz;
    LinearSmoother regeneration, push, single, opposed, triangle, square;
    BandLimiter filter;
    DryWet dryWet;
    Bypass bypassFade;
};
}
