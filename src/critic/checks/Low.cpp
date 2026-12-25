#include "critic/checks/Checks.h"
#include "dsp/core/Numbers.h"
#include <algorithm>
#include <cmath>

namespace spritz::critic
{
namespace
{
constexpr double sounds = 0.063;                // -12 dB of the usual low end
constexpr double similar = 7.9;                 // 9 dB: one that is quieter than that fills up, and doesn't fight

/** Whether the low end of the two sides consists of different things: the drums of one and the bass of the other. */
bool complementEachOther (const Scene& scene, double beat)
{
    if (! scene.out.hasStems() || ! scene.in.hasStems()) return false;
    const auto both = [&] (engine::DeckParam p) { return std::min (scene.value (scene.out, p, beat + 0.5), scene.value (scene.in, p, beat + 0.5)); };
    constexpr float off = 0.1f;
    return both (engine::DeckParam::drums) < off && both (engine::DeckParam::bass) < off;
}

struct Run { double start = 0, end = 0; };

/** The longest stretch of beats for which something is true, bridging single ones. */
template <class Test>
Run longestRun (const Heard& heard, double from, double to, const Test& test)
{
    Run best, now;
    bool isOpen = false;
    int missed = 0;

    for (int i = heard.indexOf (from); i < heard.indexOf (to); ++i)
    {
        const double beat = heard.beatOf (i);
        if (test ((std::size_t) i))
        {
            if (! isOpen) now.start = beat;
            now.end = beat + 1;
            isOpen = true;
            missed = 0;
        }
        else if (++missed > 1) isOpen = false;

        if (isOpen && now.end - now.start > best.end - best.start) best = now;
    }
    return best;
}
}

Judgment bassClash (const Evidence& e)
{
    const auto& h = e.heard;
    if (h.usualLow <= 0) return {};
    const auto& a = h.out.heard;
    const auto& b = h.in.heard;

    int beats = 0;
    double first = 0, last = 0, together = 0, apart = 0;
    for (int i = h.indexOf (0); i < h.indexOf (std::ceil (e.scene.end)); ++i)
    {
        const double x = a[(std::size_t) i].low, y = b[(std::size_t) i].low;
        if (std::min (x, y) < sounds * h.usualLow || std::max (x, y) > similar * std::min (x, y) || complementEachOther (e.scene, h.beatOf (i))) continue;
        if (beats++ == 0) first = h.beatOf (i);
        last = h.beatOf (i) + 1;
        together += h.master[(std::size_t) i].low;
        apart += x + y;
    }

    // Kicks that add up are only loud. Low ends that take from each other are what is heard as a clash.
    const double phase = beats > 0 ? toDb (together / apart) : 0;
    auto j = judged ("bass clash", Aspect::low, beats, phase < -2 ? Limits { 1, 4 } : Limits { 4, 8 });
    if (j.finding.level == Finding::Level::fine)
    {
        j.finding.text = beats == 0 ? "one low end at a time" : "both low ends for " + inBars (beats);
        return j;
    }

    j.finding.startBar = first / 4;
    j.finding.endBar = last / 4;
    j.finding.text = "both low ends play for " + inBars (beats) + ", " + barsFrom (first, last) + (phase < -2 ? ", and cancel each other by " + dsp::printNumber (-phase, 0) + " dB" : "");

    const double change = std::round (e.scene.change);
    j.finding.advice = first < change - 1 && last > change + 1 ? "turn in.low off until " + barAt (change) + ", and out.low off at " + barAt (change)
                     : first < change - 1                     ? "turn in.low off until " + barAt (last)
                                                              : "turn out.low off at " + barAt (first);
    return j;
}

Judgment bassGap (const Evidence& e)
{
    const auto& h = e.heard;
    if (h.usualLow <= 0) return {};

    // A break without bass isn't a gap. It is one if the track that leads has bass there that nobody gets to hear.
    const auto gap = longestRun (h, 0, std::ceil (e.scene.end), [&] (std::size_t i)
    {
        return h.master[i].low < sounds * h.usualLow && (h.beatOf ((int) i) < e.scene.change ? h.out : h.in).own[i].low > 0.25 * h.usualLow;
    });

    const double beats = gap.end - gap.start;
    auto j = judged ("bass gap", Aspect::low, beats, holdsBack (e.scene) ? Limits { 36, 68 } : Limits { 8, 20 });
    if (j.finding.level == Finding::Level::fine)
    {
        j.finding.text = beats < 1 ? "the low end never stops" : inBars (beats) + " without low end";
        return j;
    }

    j.finding.startBar = gap.start / 4;
    j.finding.endBar = gap.end / 4;
    j.finding.text = "no low end for " + inBars (beats) + ", " + barsFrom (gap.start, gap.end);

    const auto from = (std::size_t) h.indexOf (gap.start), to = (std::size_t) h.indexOf (gap.end);
    const bool oldHasIt = Heard::mean (h.out.own, (int) from, (int) to).low > Heard::mean (h.in.own, (int) from, (int) to).low;
    j.finding.advice = oldHasIt ? "leave out.low on until " + barAt (gap.end) : "turn in.low on at " + barAt (gap.start);
    return j;
}
}
