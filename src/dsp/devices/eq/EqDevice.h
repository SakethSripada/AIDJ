#pragma once

#include "EqBand.h"
#include "EqParameters.h"
#include "LinearPhaseEq.h"
#include "dsp/core/AudioTap.h"
#include "dsp/delay/DelayLine.h"

namespace spritz::dsp
{
/** A 24-band parametric equalizer with dynamic bands, a channel per band, and a choice of
    no latency or linear phase. eq::responseDb() draws its curve. */
class EqDevice final : public Processor
{
public:
    static std::unique_ptr<Processor> create();

    std::string_view id() const override                                { return "eq"; }
    std::string_view name() const override                              { return "Parametric EQ"; }
    bool hasSidechain() const override                                  { return true; }
    std::span<const ParameterInfo> parameters() const override          { return eq::parameterTable(); }

    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;

    int latencySamples() const override                                 { return latency; }
    double tailSeconds() const override                                 { return tail.load (std::memory_order_relaxed); }

    /** The gain change each band's dynamics are making. */
    std::span<const MeterInfo> meters() const override          { return eq::meterTable(); }
    float meterValue (std::size_t band) const override                  { return bands[band].dynamicGainDb(); }

    /** The input and output for a spectrum display, in time with each other. */
    AudioTap& inputTap()                                                { return taps[0]; }
    AudioTap& outputTap()                                               { return taps[1]; }

private:
    using Chunk = std::array<Double2, eq::tickLength>;

    std::array<float, eq::numParameters> values;
    std::array<eq::EqBand, eq::numBands> bands;
    std::array<eq::BandSettings, eq::numBands> linearSettings;
    eq::LinearPhaseEq linearPhase;
    std::array<DelayLine, 2> dryDelay;
    std::array<AudioTap, 2> taps;

    double sampleRate = 48000;
    bool isPrepared = false, isLinearPhase = false, tailChanged = true;
    int latency = 0, tickPosition = 0;
    LinearSmoother mix, outputGain, bypass, solo;
    std::atomic<double> tail { 0 };

    EqDevice();
    float value (eq::Global p) const                                    { return values[eq::indexOf (p)]; }
    double gainScale() const                                            { return value (eq::Global::gainScale) * 0.01; }
    void updateTargets();
    void updateTail();
    void beginTick();
    void processLinearPhase (Chunk& dry, Chunk& wet, int numSamples);
    void processChunk (float* left, float* right, const Double2* sidechain, int numSamples);
    static void writeTap (AudioTap&, const Chunk&, int numSamples);
};
}
