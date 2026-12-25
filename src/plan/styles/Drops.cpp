#include "plan/styles/Pair.h"
#include <algorithm>
#include <cmath>

/** Styles around a drop. */
namespace spritz::plan::writing
{
void breakdownSwap (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    const double s = p.change, n = p.bars;
    p.keepOneVoice();

    // No low end until the new track brings it: the old one is in its break, and a stray kick would show.
    p.out ("low", off);
    p.in ("low", off).at (s, 0);

    const auto* outPart = p.from.hasStems() ? "melody" : "mid";
    const auto* inPart = p.to.hasStems() ? "melody" : "mid";
    auto leaving = p.out (outPart, 0);
    auto coming = p.in (inPart, p.keysClash ? off : -12);

    if (p.keysClash)    { leaving.glide (s - 1, s, off); coming.glide (s - 1, s, 0); }
    else                { leaving.glide (0, s, -6).glide (s, n, off); coming.glide (0, s, 0); }

    p.out ("vol", 0).glide (s, n, off);
    p.in ("high", -9).glide (0, s, 0);
}

void dropSwap (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    const double s = p.change, silence = s - 0.25;

    // The last beat belongs to nobody but the echo, and then the other drop comes.
    p.outValue ("echo", 0).at (s - 0.5, 0.4f);
    p.out ("vol", 0).at (silence, off);

    const bool canRise = ! p.keysClash && std::abs (p.tempoStep) < 0.01 && ! p.bothSing (0, s);
    if (! canRise) { p.enterAt (s); return; }

    p.in ("low", off).at (s, 0);
    p.inValue ("highpass", 300).at (s, 20);
    p.in ("vol", -18).glide (0, silence, -6).at (silence, off).at (s, 0);
}

void doubleDrop (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    const double s = p.change, n = p.bars, late = s + (n - s) / 2, end = n - 1;
    p.keepOneVoice();

    // Whoever has the stronger bass carries the first half after the drop; the new track always has the second.
    const bool oldCarries = p.from.activity (Stem::bass, s, late) > p.to.activity (Stem::bass, s, late) + 0.1f;
    const double hands = oldCarries ? late : s;

    auto lowOut = p.out ("low", 0).at (s - 0.25, off);
    auto lowIn = p.in ("low", off);
    if (oldCarries) lowOut.at (s, 0).glide (late - 0.25, late, off);
    lowIn.at (hands, 0);

    // One bass and a little less of everything else keep two drops at the level of one and a half.
    p.out ("mid", 0).at (hands, -3);
    p.out ("high", 0).at (hands, -2);
    p.out ("vol", 0).glide (std::max (late, end), n, off);

    p.in ("mid", off).at (s, oldCarries ? -3.0f : 0.0f).at (hands, 0);
    p.in ("high", -14).glide (0, s, -6).at (s, oldCarries ? -2.0f : 0.0f).at (hands, 0);
}
}
