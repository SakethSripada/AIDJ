#pragma once

#include "dsp/devices/EffectFrame.h"
#include "dsp/devices/transient/HitFollower.h"
#include "dsp/devices/transient/TransientParameters.h"
#include "dsp/filter/Crossover.h"
#include "dsp/nonlinear/Waveshaper.h"

namespace spritz::dsp
{
/** Turns the start of each hit and what rings after it up or down, whatever its level. */
class TransientDevice final : public Processor, public HasWaves
{
public:
    enum Meter { gainMeter, inputMeter, outputMeter };

    TransientDevice();

    std::string_view id() const override                        { return "transient"; }
    std::string_view name() const override                      { return "Transient Shaper"; }
    std::span<const ParameterInfo> parameters() const override  { return Parameters::table; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override                         { return lookahead + clipper.latencySamples(); }
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override;
    AudioTap& waveTap() override                                { return frame.waveTap(); }

private:
    using Parameters = TransientParameters;
    using Ramp = EffectFrame::Ramp;
    static constexpr int maxChunk = EffectFrame::maxChunk;

    void applyParameters();
    void chooseFocus();
    bool hasFocus() const                                       { return values[Parameters::focus] >= 0.5f; }
    int bandSettlingSamples() const                             { return (int) (0.05 * sampleRate); }
    void processChunk (EffectFrame::Chunk&);
    void clipPeaks (EffectFrame::Chunk&);

    std::array<float, Parameters::count> values {};
    double sampleRate = 48000;
    int lookahead = 0;

    EffectFrame frame;
    HitFollower follower;
    Crossover crossover;
    BlockDelay delayed[3];                                      // the whole sound, its lows and its highs
    LinearSmoother attack, sustain, clipShare;
    std::array<LinearSmoother, 3> focusShares;
    int bandWarmUp = 0;
    float gainDb = 0, gainSmoothing = 1;
    Waveshaper clipper;
    BlockDelay unclipped;
    int clipWarmUp = 0;
    PeakMeter raised, lowered;
};
}
