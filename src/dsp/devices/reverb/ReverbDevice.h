#pragma once

#include "dsp/control/Bypass.h"
#include "dsp/control/DryWet.h"
#include "dsp/delay/DelayTime.h"
#include "dsp/devices/reverb/EarlyReflections.h"
#include "dsp/devices/reverb/PlateTail.h"
#include "dsp/devices/reverb/RoomTail.h"
#include "dsp/dynamics/Ducker.h"
#include "dsp/filter/BandLimiter.h"

namespace spritz::dsp
{
/** Room, hall, plate and ambient reverb.

    Input goes through predelay and the low and high cut, then to the early reflections and
    to one of two tails: a 16-lane feedback network for the spaces, or a plate. */
class ReverbDevice final : public Processor
{
public:
    static std::unique_ptr<Processor> create();
    ReverbDevice();

    std::string_view id() const override                            { return "reverb"; }
    std::string_view name() const override                          { return "Reverb"; }
    std::span<const ParameterInfo> parameters() const override      { return reverb::table; }

    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    double tailSeconds() const override;

private:
    /** A tail that only runs while it can be heard. */
    template <typename Tail>
    struct Engine
    {
        Tail tail;
        GradualClear clearing;
        bool isRunning = false;

        void reset (bool needed);
        void beginGrid (bool needed, float glideCoefficient);
    };

    bool isOn (reverb::Parameter p) const   { return values[p] >= 0.5f; }
    reverb::Mode mode() const               { return (reverb::Mode) (int) values[reverb::mode]; }
    DecayTimes decayTimes() const;
    double predelaySamples (double beatsPerMinute) const;
    void applySettings();
    void beginGrid();
    void prepareInput (const float* left, const float* right, StereoGrid& dry, StereoGrid& wet, int count);
    void processGrid (float* left, float* right, GridSpan);

    std::array<float, reverb::numParameters> values {};
    double sampleRate = 48000, lastTempo = 120;
    float glideCoefficient = 1;
    int gridPosition = 0;
    bool settingsChanged = true, jumpToPredelay = true;

    std::array<SincDelayLine, 2> predelayLines;
    DelayTime predelayTime;
    BandLimiter filter;
    reverb::EarlyReflections early;
    Engine<reverb::RoomTail> room;
    Engine<reverb::PlateTail> plate;
    Ducker ducker;
    DryWet dryWet;
    Bypass bypassFade;
    LinearSmoother inputOpen, plateShare, earlyLevel, tailLevel, widthAmount;
};
}
