#pragma once

#include "dsp/control/Bypass.h"
#include "dsp/dynamics/LoudnessMeter.h"
#include "dsp/dynamics/PeakLimiter.h"
#include "engine/mixer/Blocks.h"
#include "engine/mixer/fx/Tail.h"

namespace spritz::engine::mix
{
/** A limiter that is always on and lets nothing past -1 dBTP, whatever comes in. Its delay is the same
    for every bus, so that they can be mixed again afterwards. */
class SafetyLimiter
{
public:
    static constexpr float ceilingDb = -1;

    void prepare (double sampleRate);
    void reset()                                { limiter.reset(); quiet.restart(); }
    int latency() const                         { return limiter.latencySamples(); }

    /** Returns the most that it took off, in dB. */
    float process (StereoBlock&);

private:
    dsp::PeakLimiter limiter;
    std::array<float, quantum> ceiling, link;
    TailWatch quiet;                            // with nothing to do for long enough, it does nothing
    double longestRelease = 0;
    bool isResting = false;
};

/** Everything behind the sum: the limiters, headphones and booth, and the meters of the master. */
class Outputs
{
public:
    void prepare (double sampleRate);
    void reset();
    int latency() const                         { return master.latency(); }

    struct Buses
    {
        StereoBlock music;                      // decks and sampler
        StereoBlock cue;                        // the decks in the headphones, before their faders
        const StereoBlock* voice = nullptr;     // the microphone, or null
    };

    void process (Buses&, const std::array<Ramp, numMasterParams>&, const Output&);

    std::array<float, 2> masterPeak {}, cuePeak {};     // since they were last set to 0
    float reduction = 0;
    float shortTermLoudness() const             { return std::max (-70.0f, loudness.shortTerm()); }

private:
    void writeHeadphones (const StereoBlock& decks, const StereoBlock& room, const std::array<Ramp, numMasterParams>&, const Output&);

    /** The room is what booth and headphones get. It differs from the master in two ways: the microphone isn't
        in it, which would howl in the one and lag behind the speaker's own voice in the other, and the level of
        the master doesn't touch it. While there is no difference it costs nothing. */
    SafetyLimiter master, room, cue;
    dsp::LoudnessMeter loudness;
    int roomQuanta = 0, roomHold = 0;           // how much longer it is kept, and for how long at most
};
}
