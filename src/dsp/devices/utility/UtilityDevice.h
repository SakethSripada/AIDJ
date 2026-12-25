#pragma once

#include "dsp/Processor.h"
#include "dsp/control/Smoother.h"
#include "dsp/filter/Svf.h"
#include <array>

namespace spritz::dsp
{
/** Level and stereo corrections. Transparent at its defaults. */
class UtilityDevice final : public Processor
{
public:
    enum Parameter : std::size_t { gain, balance, width, bassMono, bassMonoFrequency, channels, invertLeft, invertRight, numParameters };

    UtilityDevice();

    std::string_view id() const override                        { return "utility"; }
    std::string_view name() const override                      { return "Utility"; }
    std::span<const ParameterInfo> parameters() const override;

    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t, float) override;
    void process (Block&) override;

private:
    std::array<float, numParameters> values {};
    std::array<LinearSmoother, 4> matrix;       // left from left, left from right, right from left, right from right
    LinearSmoother bassAmount;
    FrequencySmoother bassFrequency;
    Svf sideFilter;
    Svf::Coefficients lowCut;
    double sampleRate = 48000;

    void updateTargets();
};
}
