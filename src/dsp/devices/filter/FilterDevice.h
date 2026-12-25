#pragma once

#include "CutoffModulator.h"
#include "DriveStage.h"
#include "FilterModels.h"
#include "dsp/resample/HalfbandRoundTrip.h"
#include <atomic>

namespace spritz::dsp
{
/** A modulated filter with four models: clean state variable, ladder, comb and vowel. */
class FilterDevice final : public Processor
{
public:
    static std::unique_ptr<Processor> create();

    std::string_view id() const override                                { return "filter"; }
    std::string_view name() const override                              { return "Filter"; }
    bool hasSidechain() const override                                  { return true; }
    std::span<const ParameterInfo> parameters() const override          { return filter::parameterTable(); }

    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;

    int latencySamples() const override                                 { return latency; }
    double tailSeconds() const override                                 { return tail.load (std::memory_order_relaxed); }

    /** The cutoff after modulation. */
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override                       { return displayedCutoff.load (std::memory_order_relaxed); }

private:
    using Chunk = std::array<Double2, filter::tickLength>;

    filter::Values values;
    filter::Model model = filter::Model::stateVariable;
    filter::CutoffModulator modulator;
    filter::StateVariableModel stateVariable;
    filter::LadderModel ladder;
    filter::CombModel comb;
    filter::FormantModel formant;

    filter::DriveStage drive;
    HalfbandRoundTrip halfband;
    HalfbandUpsampler upsampler;
    HalfbandDownsampler wetDownsampler, dryDownsampler;
    std::array<DelayLine, 2> bypassDelay;
    double lastHz = 1000;

    LinearSmoother mix, outputGain, bypass;
    bool isPrepared = false, isSettled = false;
    int latency = 0, tickPosition = 0;
    std::atomic<float> displayedCutoff { 1000 };
    std::atomic<double> tail { 0 };

    FilterDevice();
    void updateTargets();
    void beginTick();
    bool beginModelTick();
    void processChunk (float* left, float* right, const Double2* sidechain, int numSamples);
    template <typename ModelType> void runOversampled (ModelType&, const double* hz, Chunk& dry, Chunk& wet, int numSamples);
};
}
