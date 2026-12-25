#pragma once

#include <algorithm>
#include <cmath>
#include <utility>

/** Motion of the interface: one table of times and one kind of movement. It knows nothing of
    windows, so all of it can be tested with made-up times. */
namespace spritz::ui::motion
{
/** How long things take, in seconds until 99 % of the way is done. No view has a time of its own. */
namespace time
{
inline constexpr double press = 0.0, hoverIn = 0.05, hoverOut = 0.12, release = 0.14;
inline constexpr double snap = 0.07;            // to the next grid step while something is dragged
inline constexpr double appear = 0.12, vanish = 0.09;
inline constexpr double wheel = 0.11;           // one notch of a mouse wheel, or a zoom key
inline constexpr double travel = 0.22;          // the view to another place
inline constexpr double panel = 0.18;
}

/** Whether things arrive at once. Fades of color stay, because they don't move. */
inline bool isReduced = false;

/** All times are multiplied by this. */
inline double pace = 1.0;

/** What the user chose. The system may have a setting of its own for people whom motion bothers. */
enum class Setting { system, full, reduced };
void apply (Setting);
bool isReducedBySystem();

/** A number on its way to a target: a critically damped spring, solved exactly, so the way is
    the same at 60 and at 120 frames. A new target may be given at any moment. Position and speed
    go on from where they are, so nothing jumps or restarts. */
class Glide
{
public:
    explicit Glide (double start = 0.0) : now (start), goal (start) {}

    void jump (double v)                        { now = goal = v; speed = 0.0; }

    void to (double v, double seconds)
    {
        if (isReduced) return jump (v);
        fadeTo (v, seconds);
    }

    /** For color and whatever else doesn't move: also with reduced motion. */
    void fadeTo (double v, double seconds)
    {
        if (seconds <= 0.0) return jump (v);
        goal = v;
        rate = 6.64 / (seconds * pace);         // (1 + x) e^-x is 0.01 at 6.64
    }

    /** Goes on by a time. `close` is a difference that can't be seen. Returns whether it is still moving. */
    bool step (double seconds, double close)
    {
        if (! isMoving()) return false;
        const double e = now - goal, b = speed + rate * e, decay = std::exp (-rate * seconds), rest = (e + b * seconds) * decay;
        speed = (b - rate * (e + b * seconds)) * decay;
        now = goal + rest;
        if (std::abs (rest) >= close || std::abs (speed) / rate >= close) return true;
        jump (goal);
        return false;
    }

    double value() const                        { return now; }
    double target() const                       { return goal; }
    bool isMoving() const                       { return now != goal || speed != 0.0; }

private:
    double now, goal, speed = 0.0, rate = 50.0;
};

/** Turns the times of frames into steps. After a rest the first step is one frame long and not
    the whole rest; after a hitch things go on from where they were seen, not from where they
    would have been. */
class Steps
{
public:
    double next (double seconds)
    {
        const double since = seconds - last;
        last = seconds;
        if (std::exchange (isResting, false)) return usual;
        if (since > 0.0 && since < 0.03) usual += (since - usual) * 0.1;
        return std::clamp (since, 0.0, 0.034);
    }

    void rest()                                 { isResting = true; }

private:
    double last = 0.0, usual = 1.0 / 60.0;
    bool isResting = true;
};
}
