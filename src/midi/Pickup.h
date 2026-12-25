#pragma once

/** Keeps a value from jumping to wherever a fader happens to stand when something else has moved the value since:
    the plan, an agent, the mouse, or another deck on the same fader. All positions are 0 to 1. */
namespace spritz::midi
{
enum class Takeover : unsigned char
{
    pickup,                                     // the value waits until the fader gets to it
    catchUp,                                    // it moves along at once, faster or slower, and both arrive at the end together
    jump                                        // for devices that do it by themselves, and faders with motors
};

class Pickup
{
public:
    struct Answer
    {
        bool moves = false;                     // the value goes to `position`
        float position = 0;
        /** A hand is on it, though it hasn't got to the value yet. Whoever moves the value has to stop here. */
        bool isTouched = false;
    };

    explicit Pickup (Takeover t = Takeover::pickup) : takeover (t) {}

    /** The hardware is at `hand` now, and the value at `value`. `step` is the smallest that the hardware can tell. */
    Answer move (double now, float hand, float value, float step);

    /** The control means something else from now on. */
    void forget();

    /** For showing where the hardware is while the value waits for it. */
    bool isWaiting() const                      { return hasMoved && ! isPickedUp; }
    float handAt() const                        { return last; }

private:
    Answer follow (double now, float position);

    Takeover takeover;
    bool isKnown = false, isPickedUp = false, hasMoved = false;
    float rest = 0;                             // where it stood before it was moved
    float last = 0, sent = 0;
    double movedAt = -100, followedAt = -100;
};
}
