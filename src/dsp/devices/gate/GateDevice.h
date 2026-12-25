#pragma once

#include "dsp/devices/EffectFrame.h"
#include "dsp/devices/gate/GateMotion.h"
#include "dsp/devices/gate/GateParameters.h"
#include "dsp/dynamics/DynamicsCore.h"

namespace spritz::dsp
{
/** Turns down what is quiet: a gate that a level or notes open, a downward expander, or an
    upward one that lifts the hits instead. Both channels always move together. */
class GateDevice final : public Processor, public HasWaves
{
public:
    enum Meter { gainReductionMeter, inputMeter, outputMeter };

    GateDevice();

    std::string_view id() const override                        { return "gate"; }
    std::string_view name() const override                      { return "Gate"; }
    std::span<const ParameterInfo> parameters() const override  { return Parameters::table; }
    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override                         { return latency; }
    bool hasSidechain() const override                          { return true; }
    bool takesNotes() const override                            { return true; }
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t) const override;
    AudioTap& waveTap() override                                { return frame.waveTap(); }

private:
    using Parameters = GateParameters;
    using Ramp = EffectFrame::Ramp;
    static constexpr int maxChunk = EffectFrame::maxChunk;
    static_assert (maxChunk <= DynamicsCore::maxChunk);

    void applyParameters();
    void processChunk (EffectFrame::Chunk&, std::span<const NoteEvent>);
    void findGateGain (const float* const* detected, const EffectFrame::Chunk&, std::span<const NoteEvent>, Ramp& gainDb);
    bool isOpenFor (float levelDb, float thresholdDb);
    void playNote (const NoteEvent&);
    bool isGate() const                                         { return (int) values[Parameters::mode] == Parameters::gate; }

    std::array<float, Parameters::count> values {};
    double sampleRate = 48000;
    int latency = 0;

    EffectFrame frame;
    SidechainFilter filter;
    LevelDetector level;
    DynamicsCore expander;
    GateMotion motion;
    LinearSmoother threshold, range, listen, gateShare;         // the share fades between the gate and the expanders
    BlockDelay listenDelay;                                     // lines the sidechain up with the output
    PeakMeter reduction;

    bool isOpen = false, wasExpanding = false;
    int samplesBelow = 0, holdSamples = 0, heldNotes = 0;
};
}
