#pragma once

#include "engine/mixer/fx/Insert.h"
#include <memory>

namespace spritz::engine::mix
{
/** The stems a deck plays, on their way to becoming one sound. Effects take several of them together, so
    what has gone through one of those can't be told apart afterwards. */
struct StemSet
{
    std::array<StereoBlock, numStems> blocks;
    std::array<StemMask, numStems> contents {};  // which stems are in each block; 0: none

    /** The sum of all blocks that hold any of these stems. */
    void collect (StemMask, StereoBlock& sum) const;
    /** Puts back what collect() took out, changed. */
    void replace (StemMask, const StereoBlock&);
};

/** One effect before the fader, with the fades around it: when it is switched on or off, and when it is
    moved to other stems. */
class InsertSlot
{
public:
    void prepare (std::unique_ptr<Insert>, double sampleRate);

    /** Decides what happens in this quantum. */
    void begin (const FxInput&, StemMask wanted);

    /** The stems it works on, or 0. */
    StemMask takes() const                      { return isRunning ? stems : (StemMask) 0; }
    void process (StemSet&, const FxInput&);

    /** Instead of process(), when it is off. */
    void listen (const StemSet&, StemMask wanted, const MixerTime&);
    void reset();

private:
    std::unique_ptr<Insert> effect;
    Fade presence;
    Ramp share {};
    StemMask stems = 0;
    bool isRunning = false;
};
}
