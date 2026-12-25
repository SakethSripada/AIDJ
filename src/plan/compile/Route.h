#pragma once

#include "plan/SetPlan.h"
#include <optional>
#include <span>
#include <vector>

namespace spritz::plan
{
/** The way of one track through the set: straight stretches, with loops and skips between them. All in beats. */
class Route
{
public:
    struct Stretch
    {
        double set = 0, track = 0, length = 0;              // length in beats of the set
        bool isRound = false;                               // of a loop
        double setEnd() const                               { return set + length; }
    };

    /** `ratio`: beats of the set for one of the track. */
    Route() = default;
    Route (std::span<const Loop>, std::span<const Skip>, double ratio, double lastTrackBeat);

    /** From here on it runs as the document says, to the end of the track. */
    void enter (double set, double track);

    /** From a place that has been reached before: the last beats repeat, until `until`. The next call may be
        at `until` with another length, which repeats from the same place; `goesOn` leaves the loop at its end. */
    void loop (double from, double until, double beats, bool startsNew, bool goesOn);

    void stopAt (double set);

    double start() const                                    { return stretches.empty() ? 0.0 : stretches.front().set; }
    double end() const                                      { return stretches.empty() ? 0.0 : stretches.back().setEnd(); }
    double trackAt (double set) const;                      // after a jump, if there is one right there
    std::optional<double> lastHeardAt (double track) const; // beat of the set
    std::span<const Stretch> parts() const                  { return stretches; }
    double beatsOfSetPerBeat() const                        { return ratio; }

private:
    void run (double set, double track);
    void add (double set, double track, double length);

    std::vector<Loop> loops;
    std::vector<Skip> skips;
    std::vector<Stretch> stretches;
    double ratio = 1, last = 0, loopOrigin = 0;
};
}
