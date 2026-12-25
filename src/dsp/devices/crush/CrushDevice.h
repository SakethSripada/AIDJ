#pragma once

#include "CrushParameters.h"
#include "StepTable.h"
#include "dsp/control/Bypass.h"
#include "dsp/control/DryWet.h"
#include "dsp/core/Random.h"
#include "dsp/filter/BandLimiter.h"
#include "dsp/filter/StereoSection.h"

namespace spritz::dsp
{
/** Samples the sound again, more coarsely in time and level than the project does. */
class CrushDevice final : public Processor
{
public:
    static std::unique_ptr<Processor> create()                      { return std::make_unique<CrushDevice>(); }
    CrushDevice();

    std::string_view id() const override                            { return "crush"; }
    std::string_view name() const override                          { return "Crush"; }
    bool takesNotes() const override                                { return true; }
    std::span<const ParameterInfo> parameters() const override      { return crush::table; }

    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override                             { return latency; }

private:
    /** The sampler works on input two samples old, to see one beyond the moment it samples. */
    static constexpr int lookahead = 2, latency = lookahead + crush::StepTable::reach;
    static constexpr std::size_t ringSize = 32;

    struct Channel
    {
        std::array<float, 5> recent {};                     // of the input, the newest first
        float held = 0;
        std::array<float, ringSize> output {}, direct {};   // of coming samples; what never was held
        Random random { 1 };
    };

    void updateRate();
    float quantize (float x, Channel&, float noise) const;
    void sampleAt (double before);
    void updateFilter();
    void advance (float left, float right);

    std::array<float, crush::numParameters> values {};
    double sampleRate = 48000;

    LinearSmoother gain, holding, filtering;
    FrequencySmoother rate;
    double step = 1, untilNext = 1;                         // samples between two moments, and to the next one
    float note = 60, level = 0, levelRelease = 1, noise = 0, quantum = 1;
    std::array<StereoSection, 2> inputFilter;
    std::array<StereoSection::Coefficients, 2> inputShape;
    static constexpr int updateInterval = 16;
    int untilUpdate = 0;

    std::array<Channel, 2> channels;
    std::size_t position = 0;                               // in the rings: the sample that comes out now
    Random random { 3 };
    BandLimiter outputFilter;
    DryWet dryWet;
    Bypass bypassFade;
};
}
