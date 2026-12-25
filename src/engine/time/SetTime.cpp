#include "engine/time/SetTime.h"
#include <cmath>

namespace spritz::engine
{
SetTime::SetTime (const PlanView& v, double rate) : view (v), sampleRate (rate) {}

double SetTime::beatOf (double planFrame) const     { return view.at (planFrame)->tempo.beatAt (planFrame); }

double SetTime::frameOf (double b) const
{
    const double inCurrent = view.currentRef().plan()->tempo.frameAt (b);
    return view.at (inCurrent)->tempo.frameAt (b);
}

double SetTime::extraWayAt (double passed) const
{
    const double t = std::clamp (passed / returnLength, 0.0, 1.0);
    return extraWay * t * t * (3 - 2 * t);
}

double SetTime::frameAhead (double ahead) const
{
    switch (mode)
    {
        case Mode::held:        return frameOf (beatAhead (ahead));
        case Mode::returning:   return frame + speed.integral (ahead) + extraWayAt (returnPassed + ahead) - extraWayAt (returnPassed);
        case Mode::free:
        case Mode::planned:     break;
    }

    return frame + ahead;
}

double SetTime::beatAhead (double ahead) const
{
    if (mode == Mode::free || mode == Mode::held)
        return beat + tempo.integral (ahead) / (60.0 * sampleRate);

    return beatOf (frameAhead (ahead));
}

double SetTime::bpm() const
{
    if (mode == Mode::free || mode == Mode::held) return tempo.value;
    const double planned = view.at (frame)->tempo.bpmAt (frame);
    return mode == Mode::returning ? planned * (frameAhead (quantum) - frame) / quantum : planned;
}

void SetTime::seek (Frame to)
{
    frame = (double) to;
    beat = frame * tempo.value / (60.0 * sampleRate);
    mode = view.currentRef() ? Mode::planned : Mode::free;
}

void SetTime::advance()
{
    const double nextFrame = frameAhead (quantum);

    if (mode == Mode::free || mode == Mode::held)
    {
        beat = beatAhead (quantum);
        tempo.advance (quantum);
    }

    frame = nextFrame;

    if (mode == Mode::returning)
    {
        speed.advance (quantum);
        returnPassed += quantum;

        if (returnPassed >= returnLength)
        {
            frame = std::round (frame / quantum) * quantum;
            mode = Mode::planned;
        }
    }
}

void SetTime::planSwitched()
{
    if (mode == Mode::free)         mode = Mode::planned;
    else if (mode == Mode::held)    beat = beatOf (frame);
}

void SetTime::setTempo (double bpmWanted, double glideSeconds)
{
    if (! (bpmWanted >= 10 && bpmWanted <= 1000)) return;

    if (mode == Mode::planned || mode == Mode::returning)
    {
        tempo.jumpTo (bpm());
        beat = beatOf (frame);
        mode = Mode::held;
    }

    tempo.glideTo (bpmWanted, glideSeconds * sampleRate);
}

void SetTime::release (double glideSeconds)
{
    if (mode != Mode::held) return;

    // The extra way is at most half a quantum. A quarter of a second hides it.
    returnLength = std::ceil (std::max (glideSeconds, 0.25) * sampleRate / quantum) * quantum;
    returnPassed = 0;
    speed.jumpTo ((frameAhead (quantum) - frame) / quantum);
    speed.glideTo (1, returnLength);

    const double end = frame + speed.integral (returnLength);
    extraWay = std::round (end / quantum) * quantum - end;
    mode = Mode::returning;
}

void SetTime::setBeat (double b)
{
    if (mode == Mode::free || mode == Mode::held) beat = b;
}
}
