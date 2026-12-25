#pragma once

#include "Desk.h"

/** A jog wheel. Touched on top it holds the record, which then goes exactly where the hand turns it; turned otherwise
    it pushes a playing deck forward or back in time, and looks for a place on one that stands. */
namespace spritz::midi
{
class Wheel
{
public:
    static constexpr double secondsPerTurn = 1.8;           // of a record at 33 1/3

    void touch (Desk&, int deck, bool isDown, bool canScratch, double now);
    void turn (Desk&, int deck, double turns, bool isShifted, double now);
    void tick (Desk&, double now);

    /** Lets go at once: the controller is gone, or the wheel is for another deck now. */
    void end (Desk&);
    bool isBusy() const                         { return isScratching; }

private:
    void smooth (double now);

    int scratched = 0;
    bool isTouched = false, isScratching = false;
    double anchor = 0;                          // where the track was when it was touched
    bool isAnchored = false;                    // that is known for certain
    double turned = 0;                          // since then, in seconds of the track
    double smoothed = 0, speed = 0;             // the hand's place and speed, estimated from `turned`
    double smoothedAt = 0, heardAt = 0;
    float sent = 0;
    double place = 0;                           // where the track is by what was sent, ahead of what the deck reports
    double tickedAt = 0, slowSince = 0;

    int searched = -1;                          // the deck
    double searchedTo = 0, searchedAt = -100;
};
}
