#pragma once

#include <span>
#include <vector>

namespace spritz::analysis
{
/** A beat that was heard: its number, when, and how much to believe it. */
struct HeardBeat { double number = 0, seconds = 0, weight = 1; };

/** Beats at a constant tempo. */
struct BeatLine
{
    double start = 0, period = 0.5;             // seconds
    double at (double beat) const               { return start + period * beat; }
    double bpm() const                          { return 60.0 / period; }
};

/** Least squares in which beats that lie far off count for less and less. `wide` and `narrow` are the
    distances in seconds at which a beat counts half, in the first few passes and after them. */
BeatLine fitLine (std::span<const HeardBeat>, BeatLine first, double wide, double narrow);

/** Plain least squares. */
BeatLine fitLine (std::span<const HeardBeat>);
}
