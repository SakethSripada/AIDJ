#pragma once

#include "dsp/devices/EffectFrame.h"
#include "dsp/devices/clipper/ClipperParameters.h"
#include "dsp/filter/Crossover.h"
#include "dsp/nonlinear/AntialiasedCurve.h"
#include "dsp/resample/Oversampler.h"

namespace spritz::dsp
{
/** Cuts peaks off at a ceiling. With several bands each is cut first, and then their sum. The
    oversampling filters are linear in phase, so what isn't cut comes out as it went in. */
class ClipperDevice final : public Processor, public HasWaves
{
public:
    enum Meter { removedMeter, inputMeter, outputMeter };

    ClipperDevice();

    std::string_view id() const override                        { return "clipper"; }
    std::string_view name() const override                      { return "Clipper"; }
    std::span<const ParameterInfo> parameters() const override  { return Parameters::table; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override                         { return oversamplers[0].latencySamples(); }
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override;
    AudioTap& waveTap() override                                { return frame.waveTap(); }

private:
    using Parameters = ClipperParameters;
    using Ramp = EffectFrame::Ramp;
    static constexpr int maxChunk = EffectFrame::maxChunk, maxBands = 3;

    void applyParameters();
    void processChunk (EffectFrame::Chunk&);
    void clip (EffectFrame::Chunk&, const Ramp& drives, const AntialiasedCurve::Control&);

    std::array<float, Parameters::count> values {};
    double sampleRate = 48000;
    int numBands = 1;

    EffectFrame frame;
    Crossover crossover;
    std::array<Oversampler, maxBands> oversamplers;             // the first also brings the sum down again
    std::array<AntialiasedCurve, maxBands> bandCurves;
    AntialiasedCurve curve;
    BlockDelay clean;                                           // the split sound put together again, for the mix
    LinearSmoother input, ceiling, knee, match, mix;            // the first two and the fourth in dB
    PeakMeter removed;
};
}
