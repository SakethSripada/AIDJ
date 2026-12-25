#pragma once

#include "dsp/control/Bypass.h"
#include "dsp/control/Meter.h"
#include "dsp/devices/compressor/CompressorParameters.h"
#include "dsp/dynamics/DynamicsCore.h"

namespace spritz::dsp
{
/** A compressor that works in decibels, with its detector before the gain. The styles are
    settings of one engine. */
class CompressorDevice final : public Processor
{
public:
    static std::unique_ptr<Processor> create();
    CompressorDevice();

    std::string_view id() const override                        { return "compressor"; }
    std::string_view name() const override                      { return "Compressor"; }
    std::span<const ParameterInfo> parameters() const override  { return Parameters::table; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override                         { return latency; }
    bool hasSidechain() const override                          { return true; }
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override;

private:
    using Parameters = CompressorParameters;
    static constexpr int maxChunk = DynamicsCore::maxChunk;

    struct Ramp
    {
        alignas (16) std::array<float, maxChunk> values;

        float operator[] (int n) const  { return values[(std::size_t) n]; }
        float& operator[] (int n)       { return values[(std::size_t) n]; }
        float* data()                   { return values.data(); }
    };

    struct Smoothers
    {
        LinearSmoother makeup, mix, output, listen;

        std::array<LinearSmoother*, 4> all()
        {
            return { &makeup, &mix, &output, &listen };
        }
    };

    void applyParameters();
    void processChunk (float* const* audio, const float* const* sidechain, int numSamples);

    std::array<float, Parameters::count> values {};
    double sampleRate = 48000;
    int latency = 0;

    Smoothers smooth;
    SidechainFilter filter;
    DynamicsCore dynamics;
    Bypass bypass;
    BlockDelay listenDelay;                 // lines the sidechain up with the output
    PeakMeter reduction, inputLevel, outputLevel;
    float mostReduction = 0;
};
}
