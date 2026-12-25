#pragma once

#include "EngineTests.h"
#include <random>

namespace spritz::engine::test
{
/** Dice that fall the same on every system, which the distributions of the standard library don't. */
class Dice
{
public:
    explicit Dice (std::uint32_t seed) : random (seed) {}

    int below (int n)                                   { return (int) (random() % (std::uint32_t) n); }
    double between (double low, double high)            { return low + (high - low) * (double) random() / 4294967296.0; }
    bool oneIn (int n)                                  { return below (n) == 0; }

private:
    std::mt19937 random;
};

/** A set such as nobody would play: tracks on every deck, at tempos that glide and step, with loops and jumps
    on their tapes, and lanes for any parameter. */
struct RandomPlan
{
    int decks = 4;
    double beats = 96;
    double effects = 1;                                 // how many lanes for them, 0 to 1
    bool withStretch = true;

    std::shared_ptr<CompiledPlan> make (std::uint32_t seed) const;
};

/** Anything that a hand may do in the middle of a plan, on one of these decks. */
Command::What randomTouch (Dice&, int decks);

/** An engine and what comes out of it. */
struct Device
{
    explicit Device (Config c = {}) : engine (c)
    {
        out.master = { block.channels[0].data(), block.channels[1].data() };
    }

    void run (int quanta);
    void runTo (Frame);
    std::vector<Event> takeEvents();

    Engine engine;
    StereoBlock block;
    Output out;
    std::vector<float> heard;                           // the left side of the master
};
}
