#pragma once

#include "engine/core/Ramp.h"
#include "engine/time/PlanView.h"

namespace spritz::engine
{
/** The clock of the set. Its frames are those of the plan.

    As long as nobody touches the tempo, a rendered frame is a frame of the plan. When a hand holds the
    tempo, beats pass at that tempo, and the plan is played at the beats that are reached: faster or
    slower than it was written, with everything in its place. After the release the clock glides back
    and lands on a multiple of a quantum again.

    `ahead` always means rendered frames from the start of the current quantum. */
class SetTime
{
public:
    SetTime (const PlanView&, double sampleRate);

    double frameAhead (double ahead) const;
    double beatAhead (double ahead) const;
    double bpm() const;

    double now() const                                  { return frame; }
    bool isTaken() const                                { return mode == Mode::held; }

    void seek (Frame);
    void advance();

    /** After the view has changed its current plan. */
    void planSwitched();

    void setTempo (double bpm, double glideSeconds);
    void release (double glideSeconds);

    /** Without a plan, the beats can be moved to fit the first deck that plays. */
    void setBeat (double beat);

private:
    enum class Mode { free, planned, held, returning };

    double beatOf (double planFrame) const;
    double frameOf (double beat) const;

    const PlanView& view;
    double sampleRate;
    Mode mode = Mode::free;

    double frame = 0;
    double beat = 0;                                    // while free or held
    Ramp tempo { 120, 120, 0 };                         // BPM, while free or held

    /** The speed of the plan while returning, and a small extra way that makes it land on a quantum. */
    Ramp speed { 1, 1, 0 };
    double returnLength = 0, returnPassed = 0, extraWay = 0;

    double extraWayAt (double passed) const;
};
}
