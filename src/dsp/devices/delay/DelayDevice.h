#pragma once

#include "dsp/control/Bypass.h"
#include "dsp/control/DryWet.h"
#include "dsp/delay/DelayTime.h"
#include "dsp/delay/LoopDiffuser.h"
#include "dsp/devices/delay/DelayParameters.h"
#include "dsp/dynamics/Ducker.h"
#include "dsp/filter/BandLimiter.h"
#include "dsp/nonlinear/LoopSaturator.h"

namespace spritz::dsp
{
/** A stereo echo with filters, saturation and diffusion inside the feedback loop.

    Each pass goes: read, low and high cut, diffusion, saturation, DC block, feedback, write. */
class DelayDevice final : public Processor
{
public:
    static std::unique_ptr<Processor> create();
    DelayDevice();

    std::string_view id() const override                            { return "delay"; }
    std::string_view name() const override                          { return "Delay"; }
    std::span<const ParameterInfo> parameters() const override      { return delay::table; }

    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    double tailSeconds() const override;

private:
    struct Pair { float left = 0, right = 0; };

    /** Two by two, applied to a left/right or mid/side pair. */
    struct Matrix
    {
        float a = 1, b = 0, c = 0, d = 1;
        Pair operator() (Pair x) const { return { a * x.left + b * x.right, c * x.left + d * x.right }; }
    };

    /** How a mode connects input, delay lines and output. */
    struct Routing
    {
        Matrix input, decode, feedback;
        static Routing forMode (delay::Mode);
        static Routing between (const Routing&, const Routing&, float position);
    };

    struct Channel
    {
        SincDelayLine line;
        DelayTime time;
        LoopDiffuser diffuser;
        LoopSaturator saturator;
        double dcState = 0;
    };

    bool isOn (delay::Parameter p) const    { return values[p] >= 0.5f; }
    void updateTimes (double beatsPerMinute);
    double targetSamples (delay::Parameter milliseconds, delay::Parameter note, double beatsPerMinute) const;
    void applyFilter();
    Pair read (float frozen);
    Pair recirculate (Pair, float frozen);
    float readChannel (Channel&, double extraDelay);

    std::array<float, delay::numParameters> values {};
    double sampleRate = 48000, lastTempo = 120, longestDelay = 0, dcCoefficient = 0;
    bool jumpToTimes = true;

    std::array<Channel, 2> channels;
    BandLimiter filter;
    Ducker ducker;
    DryWet dryWet;
    Bypass bypassFade;
    LinearSmoother feedbackGain, freezeAmount, driveAmount, widthAmount, modulation, routingPosition;
    Routing routing, routingFrom, routingTo;
    double modPhase = 0;
};
}
