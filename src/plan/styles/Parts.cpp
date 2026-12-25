#include "plan/styles/Pair.h"
#include <algorithm>
#include <cmath>

/** Styles that move single parts of the tracks. Without stems the bands stand in for them: lows for drums
    and bass, mids for melody and voice, highs for the hats. */
namespace spritz::plan::writing
{
void drumsOnly (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    const double s = p.change, half = s / 2, n = p.bars;
    p.swapLows (s);

    if (p.to.hasStems())
    {
        p.in ("drums", -9).glide (0, half, 0);
        p.in ("bass", off).at (s, 0);
        auto melody = p.in ("melody", off);
        if (! p.keysClash) melody.at (half, -12).glide (half, s, 0);
        melody.at (s, 0);
        p.in ("vocals", off).at (p.voiceEntersAt (s, 1), 0);
    }
    else
    {
        p.in ("mid", -18).at (s, 0);
        p.in ("high", -15).glide (0, half, -4).glide (half, s, 0);
    }

    if (p.from.hasStems())
    {
        p.out ("drums", 0).glide (s - 0.25, s, off);
        p.out ("bass", 0).glide (s - 0.25, s, off);
        p.out ("vocals", 0).glide (s - 0.25, s, off);
        auto melody = p.out ("melody", 0);
        if (p.keysClash)    melody.glide (s - 0.25, s, off);
        else                melody.glide (0, s, -3).glide (s, n, off);
    }
    else
    {
        p.out ("mid", 0).glide (0, s, p.keysClash ? -15.0f : -6.0f).glide (s, n, off);
        p.out ("high", 0).glide (s - 0.25, s, off);
    }
}

void drumBridge (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    const double s = p.change, half = s / 2, leaves = std::min (1.0, half);

    if (p.from.hasStems())
    {
        for (const auto* part : { "bass", "melody", "vocals" }) p.out (part, 0).glide (0, leaves, off);
        p.out ("drums", 0).glide (half - 0.25, half, off);
    }
    else
    {
        p.out ("mid", 0).glide (0, leaves, -20).glide (half - 0.25, half, off);
        p.out ("low", 0).glide (half - 0.25, half, off);
        p.out ("high", 0).glide (half - 0.25, half, off);
    }

    if (p.to.hasStems())
    {
        p.in ("drums", off).at (half, 0);
        for (const auto* part : { "bass", "melody" }) p.in (part, off).at (s, 0);
        p.in ("vocals", off).at (p.voiceEntersAt (s, std::min (2.0, half)), 0);
    }
    else
    {
        p.in ("low", off).at (half, 0);
        p.in ("high", off).at (half, 0);
        p.in ("mid", off).at (half, -20).at (s, 0);
    }
}

void vocalOver (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    const double s = p.change, n = p.bars, half = s / 2;
    if (! p.from.sings (s, n) || ! p.from.hasStems()) { bassSwap (mix, from, to, plan); return; }

    p.swapLows (s);
    for (const auto* part : { "drums", "bass" }) p.out (part, 0).glide (s - 0.25, s, off);

    auto melodyOut = p.out ("melody", 0);
    if (p.keysClash)    melodyOut.glide (s - 0.25, s, off);
    else                melodyOut.glide (half, s, off);

    // The last words leave through the echo, and the voice of the new track comes after them.
    const double last = std::max (s, n - 0.5);
    p.out ("vocals", 0).glide (n - 0.25, n, off);
    p.outValue ("echo", 0).at (last, 0.5f);

    if (p.to.hasStems())
    {
        p.in ("vocals", off).at (n, 0);
        p.in ("drums", -12).glide (0, s, 0);
        auto melody = p.in ("melody", off);
        if (! p.keysClash) melody.at (half, -15);
        melody.glide (half, s, -2.5f).glide (n - 0.25, n, 0);
    }
    else
    {
        p.in ("mid", -15).glide (half, s, -2.5f).glide (n - 0.25, n, 0);
        p.in ("high", -18).glide (0, s, 0);
    }
}

void vocalHandOff (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    const double s = p.change, n = p.bars, half = s / 2;
    if (! p.from.hasStems() || ! p.to.hasStems()) { bassSwap (mix, from, to, plan); return; }

    // The voice changes first, over the old music, which then changes under the new voice.
    const auto line = p.from.phraseAt (half);
    const double hands = std::min (line.end, s);
    p.out ("vocals", 0).glide (hands - 0.25, hands, off);
    p.in ("vocals", off).at (std::min (p.to.phraseAt (hands).start < hands ? p.to.nextPhrase (hands) : hands, s), 0);

    p.swapLows (s);
    for (const auto* part : { "drums", "bass" })
    {
        p.out (part, 0).glide (s - 0.25, s, off);
        p.in (part, off).at (s, 0);
    }

    p.in ("melody", off).at (s, 0);
    auto melody = p.out ("melody", 0);
    if (p.keysClash)    melody.glide (s - 0.25, s, off);
    else                melody.glide (s - 0.25, s, -6).glide (s, n, off);
}

void vocalBridge (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    const double s = p.change, silence = s - 0.25;

    // Half of the time one long loop, then ever shorter ones: 4 bars, 2, 1, a half.
    double length = 4;
    while (length > s / 2 && length > 0.125) length /= 2;
    auto loop = p.outValue ("loop", (float) (length * 4));
    for (const double at : { 0.5, 0.75, 0.875 }) loop.at (s * at, (float) ((length /= 2) * 4));

    if (p.from.hasStems())
    {
        // Without a voice there, a riff does the same job.
        const bool useVoice = p.from.sings (0, s / 2);
        for (const auto* part : { "drums", "bass", useVoice ? "melody" : "vocals" }) p.out (part, off);
    }
    else
    {
        p.out ("low", off);
        p.out ("high", -6);
    }

    p.out ("vol", 0).at (s, off);
    p.in ("low", off).at (s, 0);
    p.inValue ("highpass", 600).glide (0, s, 20);
    p.in ("vol", -10).glide (0, silence, 0).at (silence, off).at (s, 0);
    if (p.to.hasStems()) p.in ("vocals", off).at (s, 0);
}

void stemRelay (Mix& mix, const Track& from, const Track& to, const SetPlan& plan)
{
    Pair p (mix, from, to, plan);
    const double s = p.change, half = s / 2, n = p.bars, last = s + (n - s) / 2;

    const auto relay = [&] (std::string_view lane, double bar)
    {
        p.out (lane, 0).glide (bar - 0.25, bar, off);
        p.in (lane, off).glide (bar - 0.25, bar, 0);
    };

    if (p.from.hasStems() && p.to.hasStems())
    {
        relay ("drums", 0);
        relay ("bass", p.keysClash ? s : half);
        relay ("melody", s);
        relay ("vocals", p.bothSing (s, n) || p.keysClash ? s : last);
        return;
    }

    relay ("high", 0);
    relay ("low", half);
    relay ("mid", s);
}
}
