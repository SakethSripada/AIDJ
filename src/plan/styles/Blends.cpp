#include "plan/styles/Pair.h"
#include <algorithm>
#include <cmath>

/** Styles in which both tracks run through each other for a while. */
namespace spritz::plan::writing
{
namespace
{
/** Where the tracks would fight, the one without stems changes its mids at once instead of slowly. */
struct Fight
{
    bool out = false, in = false;
};

Fight settle (Pair& p)
{
    const bool voices = p.bothSing (0, p.change) || p.bothSing (p.change, p.bars);
    p.keepOneVoice();

    if (p.keysClash)
    {
        if (p.from.hasStems())  p.out ("melody", 0).glide (p.change - 0.25, p.change, off);
        if (p.to.hasStems())    p.in ("melody", off).at (p.change, 0);
    }

    const bool any = voices || p.keysClash;
    return { any && ! p.from.hasStems(), any && ! p.to.hasStems() };
}

/** Mids and highs of the new track are there from the start, as loud as can be under the old one: a track
    that nobody hears yet isn't being mixed, and one that suddenly appears at the switch is a cut. */
void blend (Pair& p)
{
    const auto fight = settle (p);
    const double s = p.change, half = s / 2, n = p.bars, late = s + (n - s) / 2;
    p.swapLows (s);

    auto outMid = p.out ("mid", 0);
    if (fight.out)  outMid.glide (s - 0.25, s, -15).glide (s, n, off);
    else            outMid.glide (0, s, -4).glide (s, late, -9).glide (late, n, off);

    p.out ("high", 0).glide (0, half, -2).glide (half, s, -5).glide (s, late, -9).glide (late, n, off);

    auto inMid = p.in ("mid", fight.in ? -15.0f : -12.0f);
    if (fight.in)   inMid.at (s, 0);
    else            inMid.glide (0, half, -5).glide (half, s, 0);

    p.in ("high", -11).glide (0, half, -5).glide (half, s, -1).glide (s, std::min (s + 1, n), 0);
}
}

void bassSwap (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    blend (p);
}

void shortBlend (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    blend (p);
}

void longBlend (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    const auto fight = settle (p);
    const double s = p.change, half = s / 2, n = p.bars, late = s + (n - s) / 2;
    p.swapLows (s);

    // Hats first, then mids, then the low end: three small steps instead of one that is noticed.
    p.in ("high", -14).glide (0, half, -5).glide (half, s, -1).glide (s, std::min (s + 1, n), 0);

    auto inMid = p.in ("mid", off);
    if (fight.in)   inMid.at (s, 0);
    else            inMid.at (half, -12).glide (half, s, 0);

    auto outMid = p.out ("mid", 0);
    if (fight.out)  outMid.glide (s - 0.25, s, -15).glide (s, n, off);
    else            outMid.glide (half, s, -3).glide (s, late, -9).glide (late, n, off);

    p.out ("high", 0).glide (half, s, -3).glide (s, late, -10).glide (late, n, off);
}

void loopOut (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    blend (p);

    const double left = p.from.barsLeft();
    const double bars = left >= 4 ? 4 : left >= 2 ? 2 : left >= 1 ? 1 : 0.5;
    p.outValue ("loop", (float) (bars * 4));

    // A looped line of a song sounds like a mistake; without the voice it is a groove.
    if (p.from.hasStems() && p.from.sings (0, bars)) p.out ("vocals", off);
}

void loopIn (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    blend (p);

    // Whole rounds up to the switch, so that the loop is left at its end and not in the middle.
    double bars = 4;
    while (bars > 0.25 && (bars > p.change || std::abs (std::remainder (p.change, bars)) > 1.0e-6)) bars /= 2;
    if (p.change >= bars) p.inValue ("loop", (float) (bars * 4)).at (p.change, 0);
}

void filterFade (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    p.keepOneVoice();
    p.swapLows (p.change);

    p.outValue ("highpass", 20).glide (0, p.bars, 1500);
    p.outValue ("resonance", 0.3f);
    p.out ("vol", 0).glide (p.change, p.bars, off);

    p.inValue ("lowpass", 300).glide (0, p.change, 20000);
    p.in ("vol", -6).glide (0, p.change, 0);

    if (p.keysClash)
    {
        if (p.from.hasStems())  p.out ("melody", 0).glide (p.change - 0.25, p.change, off);
        if (p.to.hasStems())    p.in ("melody", off).at (p.change, 0);
        else                    p.inValue ("lowpass", 300).at (p.change, 20000);
    }
}
}
