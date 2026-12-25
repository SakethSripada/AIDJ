#pragma once

#include "engine/mixer/Blocks.h"

namespace spritz::engine::mix
{
/** What an effect knows about the quantum it works on. */
struct FxInput
{
    MixerTime time;
    Ramp amount;
    std::array<Ramp, numFxSettings> settings;

    float setting (int i) const                 { return settings[(std::size_t) i].end; }

    /** The beat of the set at a frame of the quantum. */
    double beatAt (int frame) const             { return time.beat + frame * time.beatsPerFrame; }
};

/** An effect that shapes the sound itself and stands before the fader. It adds no delay.

    While it is switched on, off or over to other stems, its owner fades between the sound with and
    without it, so it may start from nothing at reset(). */
class Insert
{
public:
    virtual ~Insert() = default;

    virtual void reset() = 0;
    virtual void process (StereoBlock&, const FxInput&) = 0;

    /** Gets the sound while the effect is off, for one that needs to know what came before. */
    virtual void listen (const StereoBlock&, const MixerTime&) {}
};
}
