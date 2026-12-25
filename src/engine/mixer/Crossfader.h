#pragma once

#include "engine/mixer/Blocks.h"

namespace spritz::engine::mix
{
/** The gain that the crossfader gives to each deck.

    A blend keeps the loudness even: the powers of both sides add up to one. That holds for two different
    tracks. When both sides play the same one, in step, their waves add up instead and the middle would be
    3 dB too loud. So it measures how alike the sides are, and goes over to gains that add up to one. */
class Crossfader
{
public:
    /** This much of the way is closed for certain at each end, since real faders don't quite arrive. */
    static constexpr float deadZone = 0.02f;

    struct Sides
    {
        float left = 1, right = 1;
    };

    /** The gains for a position from -1 to 1, a curve from 0 (blend) over 0.5 (both
        fully open in the middle) to 1 (cut), and a likeness from
        0 (different sounds) to 1 (the same). */
    static Sides gains (float position, float curve, float likeness);

    void prepare (double sampleRate);
    void reset();

    void begin (Ramp position, Ramp curve);
    Ramp gainFor (Ramp side) const;

    /** Hears what a deck plays, before the crossfader. Then finish() compares the sides. */
    void listen (const StereoBlock&, float fader, float side);
    void finish();

private:
    Sides before, after;
    std::array<StereoBlock, 2> sums;
    std::array<bool, 2> isHeard {};
    double leftPower = 0, rightPower = 0, common = 0, forget = 1;
    float likeness = 0;
    bool isFresh = true, isBetween = false;
};
}
