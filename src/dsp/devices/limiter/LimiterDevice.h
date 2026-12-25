#pragma once

#include "dsp/control/Bypass.h"
#include "dsp/devices/limiter/LimiterParameters.h"
#include "dsp/dynamics/LoudnessMeter.h"
#include "dsp/dynamics/PeakLimiter.h"
#include "dsp/nonlinear/Waveshaper.h"

namespace spritz::dsp
{
/** A true-peak limiter and maximizer for the master or any bus. */
class LimiterDevice final : public Processor
{
public:
    static std::unique_ptr<Processor> create();
    LimiterDevice();

    std::string_view id() const override                        { return "limiter"; }
    std::string_view name() const override                      { return "Limiter"; }
    std::span<const ParameterInfo> parameters() const override  { return Parameters::table; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override;
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override;

private:
    using Parameters = LimiterParameters;

    void applyParameters();
    void processChunk (float* left, float* right, int numSamples);
    void clip (float* left, float* right, int numSamples);
    void matchLoudness (float* left, float* right, int numSamples, bool isUpdated);

    static constexpr int maxChunk = 256;
    using Ramp = std::array<float, maxChunk>;

    std::array<float, Parameters::count> values {};
    double sampleRate = 48000;

    LinearSmoother gain, ceiling, link, clipCeiling, clipFade, matchGain;
    Bypass bypass;
    BlockDelay clipDry;
    Waveshaper clipper;
    int clipWarmUp = 0;                 // samples until the clipper's filters have settled
    PeakLimiter limiter;
    bool wasPlaying = false;

    TruePeakMeter truePeak;
    PeakMeter reduction;
    LoudnessMeter inputLoudness, outputLoudness;
};
}
