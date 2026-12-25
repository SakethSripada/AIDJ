#pragma once

#include "Copies.h"
#include "Flanger.h"
#include "Phaser.h"
#include "Rotary.h"
#include "Tremolo.h"
#include "dsp/control/Bypass.h"
#include "dsp/control/DryWet.h"

namespace spritz::dsp
{
/** Chorus, flanger, phaser, tremolo and their relatives in one device, as they share most of their
    settings and people try one after the other.

    A new type or number of stages starts beside the old one and fades in once it has filled up. */
class ModulationDevice final : public Processor
{
public:
    static std::unique_ptr<Processor> create()                      { return std::make_unique<ModulationDevice>(); }
    ModulationDevice();

    std::string_view id() const override                            { return "modulation"; }
    std::string_view name() const override                          { return "Modulation"; }
    std::span<const ParameterInfo> parameters() const override      { return modulation::table; }

    void prepare (const Setup&) override;
    void reset() override;
    void setParameter (std::size_t index, float value) override;
    void process (Block&) override;
    int latencySamples() const override                             { return latency; }
    double tailSeconds() const override;

    /** The place in the cycle, and for the rotary speaker the angles of the horn and the drum, from
        0 to 1. For the drawing. */
    std::span<const MeterInfo> meters() const override;
    float meterValue (std::size_t index) const override             { return positions[index].load (std::memory_order_relaxed); }

private:
    /** One of each kind, so that any two can sound during a change. */
    struct Slot
    {
        struct Configuration
        {
            modulation::Type type = modulation::Type::chorus;
            int stages = 0;                                 // only counts for the phaser
            bool operator== (const Configuration&) const = default;
        };

        Configuration configuration;
        modulation::Copies chorus { modulation::Type::chorus }, ensemble { modulation::Type::ensemble }, dimension { modulation::Type::dimension },
                           vibrato { modulation::Type::vibrato }, doubler { modulation::Type::doubler };
        modulation::Flanger flanger;
        modulation::Phaser phaser;
        modulation::Tremolo tremolo { modulation::Type::tremolo }, harmonicTremolo { modulation::Type::harmonicTremolo };
        modulation::Rotary rotary;

        std::array<modulation::Movement*, 10> all()
        {
            return { &chorus, &ensemble, &dimension, &flanger, &phaser, &vibrato, &tremolo, &harmonicTremolo, &rotary, &doubler };
        }

        modulation::Movement& current()     { return *all()[(std::size_t) configuration.type]; }
    };

    /** Where the movement is, in cycles since the start of the song or of the sound. */
    struct Clock
    {
        double cycles = 0, perSecond = 1;
        bool hasJumped = false;
    };

    /** Splits off the lows that stay still. Both parts add up to the input again. */
    struct Splitter
    {
        FrequencySmoother hz;
        LinearSmoother amount;                              // 0 when it is off
        double share = 0;
        std::array<std::array<double, 2>, 2> states {};
    };

    using Pair = std::array<std::vector<float>, 2>;

    Slot::Configuration wantedConfiguration() const;
    void start (Slot&, const Slot::Configuration&);
    void updateClock (Clock&, modulation::Parameter free, modulation::Parameter synced, const Transport&);
    void splitLows (int numSamples);
    void processChunk (int start, int numSamples);
    void render (Slot&, Pair& to, int start, int numSamples);
    void publish();

    modulation::Values values {};
    double sampleRate = 48000, seconds = 0;
    int latency = 8, within = 0;

    std::array<Slot, 2> slots;
    std::size_t active = 0;
    int changePosition = -1, warmUpLength = 1, fadeLength = 1;      // -1 while nothing changes

    Clock slowClock, pulseClock;
    int lastShape = 0;
    Splitter splitter;
    BlockDelay highDelay;
    Pair input, highs, wet, nextWet;
    DryWet dryWet;
    Bypass bypassFade;
    std::array<std::atomic<float>, 2> positions {};
};
}
