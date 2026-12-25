#include "plan/styles/Pair.h"
#include <algorithm>
#include <cmath>

/** Styles in which the old track ends and the new one begins. They work for any two tracks. */
namespace spritz::plan::writing
{
void cut (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    if (p.bars <= 0) return;                    // the tracks simply follow each other
    p.out ("vol", 0).at (p.change, off);
    p.enterAt (p.change);
}

void echoOut (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    const double s = p.change;

    // The echo takes in the last half bar and rings on after the fader has closed.
    p.outValue ("echo", 0).at (s - 0.5, 0.7f);
    if (p.from.bpm() >= 140) p.outValue ("echo.time", 0.5f);
    if (p.to.sings (s, s + 2)) p.outValue ("echo.feedback", 0.35f);
    p.out ("vol", 0).at (s, off);
    p.enterAt (s);
}

void loopRoll (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    const double s = p.change, quarter = s / 4;

    double length = 1;
    while (length > quarter && length > 1.0 / 32) length /= 2;
    auto loop = p.outValue ("loop", (float) (length * 4));
    for (int i = 1; i < 4; ++i) loop.at (quarter * i, (float) ((length /= 2) * 4));

    p.outValue ("highpass", 30).glide (0, s, 800);
    p.outValue ("reverb", 0).glide (0, s, 0.4f);
    p.out ("vol", 0).at (s - 0.125, off);
    p.enterAt (s);
}

void brake (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    p.outValue ("platter", 1).glide (std::max (0.0, p.change - 1), p.change, 0, Curve::Shape::exponential);
    p.out ("vol", 0).at (p.change, off);
    p.enterAt (p.change);
}

void spinback (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    const double spin = std::max (0.0, p.change - 0.5);
    p.outValue ("platter", 1).at (spin, -3.5f).glide (spin, p.change, -0.5f);
    p.outValue ("lowpass", 20000).at (spin, 5000);
    p.out ("vol", 0).at (p.change, off);
    p.enterAt (p.change);
}

void tempoReset (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    const double s = p.change, dissolved = std::min (1.0, s / 2);

    // What has a beat goes first. In the tail that stays nobody can hear a tempo change.
    if (p.from.hasStems())
        for (const auto* part : { "drums", "bass" }) p.out (part, 0).glide (0, dissolved, off);

    p.out ("low", 0).glide (0, dissolved, off);
    p.outValue ("reverb", 0).glide (0, dissolved, 0.8f);
    p.outValue ("reverb.decay", 8);
    p.out ("vol", 0).glide (dissolved, s - 0.25, -9).glide (s - 0.25, s, off);
    p.enterAt (s);
}
}
