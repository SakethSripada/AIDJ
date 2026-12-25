#pragma once

#include "engine/mixer/SendSlot.h"
#include "engine/mixer/fx/Tail.h"
#include "engine/mixer/fx/Noise.h"
#include <utility>

namespace spritz::engine::mix
{
/** The way of one deck through the mixer, from its stems to what it adds to the master. */
class Strip
{
public:
    using Params = std::array<Ramp, numDeckParams>;

    Strip (double sampleRate, std::uint64_t seed);

    void reset();

    /** Up to the fader. Returns false if there is nothing to hear and nothing was done. */
    bool processSound (DeckSound&, const Params&, const MixerTime&);

    /** The fader, and what rings on behind it. Returns false if output() is silent. */
    bool processFader (const Params&, Ramp crossfader, const MixerTime&);

    const StereoBlock& beforeFader() const      { return sound; }
    const StereoBlock& output() const           { return finished; }
    const std::array<float, numStems>& stemPower() const    { return power; }     // of the quantum, each sample's mean

    /** True once if something that wasn't a number had to be thrown away. */
    bool takeBad()                              { return std::exchange (wasBad, false); }

private:
    void loadStems (DeckSound&, const Params&);
    void runStemEffects (const Params&, const MixerTime&);
    void startAgain();
    void sleep();

    static constexpr std::size_t rollSlot = 0, numInserts = 5;

    double silenceBeforeSleep;
    std::array<InsertSlot, numInserts> inserts;
    SendSlot<Echo> echo;
    SendSlot<Reverb> reverb;
    Noise noise;
    Tone tone;

    StemSet set;
    StereoBlock sound, finished;
    std::array<float, numStems> power {};
    float loadGain = 1;
    Fade stemsApply, recovery;
    TailWatch quiet;
    bool isAwake = false, hadSound = false, hasStems = false, wasBad = false;
};
}
