#include "plan/Styles.h"
#include "dsp/core/Numbers.h"
#include "plan/Notation.h"
#include "plan/styles/Pair.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace spritz::plan
{
namespace
{
constexpr std::array table {
    Style { "bass swap", "Both run through each other and the low end changes hands on the switch. The usual choice when there is an intro and an outro; busy mids on both sides get muddy.",
            16, 2, 0.5, false, TempoMove::blend, writing::bassSwap },
    Style { "long blend", "Highs, then mids, then lows of the new track, so slowly that nobody notices. For techno and deep house with little harmony; tedious with songs.",
            32, 8, 0.5, false, TempoMove::blend, writing::longBlend },
    Style { "short blend", "A bass swap in 8 bars, for a dense set. Leaves no time to hide two voices.",
            8, 1, 0.5, false, TempoMove::blend, writing::shortBlend },
    Style { "drums only", "The drums of the new track come in under the old one, and its music only at the switch. For an outro over a melodic intro; two different grooves clatter.",
            16, 2, 0.5, true, TempoMove::blend, writing::drumsOnly },
    Style { "drum bridge", "Music out, drums alone, drums of the other, music in. Works between any two keys; more than 16 bars lose the floor.",
            16, 2, 1, true, TempoMove::blend, writing::drumBridge },
    Style { "breakdown swap", "The new track grows out of the break of the old one, where no kick shows a change of key or tempo. Needs a break without drums at the start of the mix.",
            16, 4, 0.5, false, TempoMove::during, writing::breakdownSwap },
    Style { "drop swap", "The build of one track ends in the drop of the other. The biggest moment there is, if the drop is at least as strong as the one everybody expects.",
            8, 1, 1, false, TempoMove::atSwitch, writing::dropSwap },
    Style { "double drop", "Both drops at the same time, with one bass. Needs matching keys, tempos within 3 % and a sparse track against a melodic one; twice an hour at most.",
            32, 4, 0.5, false, TempoMove::blend, writing::doubleDrop },
    Style { "vocal over", "The voice of the old track sings on over the new one. For a line everybody knows over a stronger beat; needs stems and keys that fit.",
            32, 4, 0.25, true, TempoMove::blend, writing::vocalOver },
    Style { "vocal hand-off", "The new voice answers over the old music, which then changes under it. For songs that follow in words or mood; needs stems of both.",
            16, 2, 0.5, true, TempoMove::blend, writing::vocalHandOff },
    Style { "vocal bridge", "A line of the old track repeats in ever shorter loops into the drop of the new one. The line has to survive being cut into pieces.",
            8, 2, 1, true, TempoMove::blend, writing::vocalBridge },
    Style { "echo out", "The old track disappears into its echo and the new one starts on the one. Gets out of anything, in any key and tempo.",
            2, 0.5, 0.5, false, TempoMove::atSwitch, writing::echoOut },
    Style { "filter fade", "The old track thins out from below while the new one opens up from above. For disco and house; dull over voices or twice in a row.",
            16, 2, 0.5, false, TempoMove::blend, writing::filterFade },
    Style { "cut", "From one beat to the next. For hip-hop, contrasts and big drops; never in the middle of a word.",
            0, 0, 0, false, TempoMove::atSwitch, writing::cut },
    Style { "loop out", "Loops 4 bars of the old track from where the mix begins, and blends out of them. For a track that has no outro or ends too early.",
            16, 2, 0.5, false, TempoMove::blend, writing::loopOut },
    Style { "loop in", "Loops the start of the new track under the old one until the switch. For an intro that is too short.",
            16, 2, 0.5, false, TempoMove::blend, writing::loopIn },
    Style { "loop roll", "Loops that halve four times, thinner and wetter, into the first beat of the new track. Replaces a missing build; once in ten minutes.",
            4, 1, 1, false, TempoMove::atSwitch, writing::loopRoll },
    Style { "brake", "The record stops and the new one starts. For hip-hop and for changing the tempo; needs something loud to stop.",
            1, 0.25, 1, false, TempoMove::atSwitch, writing::brake },
    Style { "spinback", "The record is pulled back for two beats, and the new one starts. A joke that works once a night.",
            1, 0.5, 1, false, TempoMove::atSwitch, writing::spinback },
    Style { "stem relay", "One part after the other changes over: drums, bass, melody, voice. Needs the same tempo and keys that fit; without stems it is done with the bands.",
            32, 4, 0.5, true, TempoMove::blend, writing::stemRelay },
    Style { "tempo reset", "The old track dissolves into reverb and the new one starts at its own tempo. For jumps over 8 %; more than 15 seconds without a beat empty the floor.",
            4, 1, 1, false, TempoMove::atSwitch, writing::tempoReset },
};

std::string plain (std::string_view name)
{
    auto result = dsp::lowerCase (dsp::trimmed (name));
    std::replace (result.begin(), result.end(), '-', ' ');
    std::replace (result.begin(), result.end(), '_', ' ');
    return result;
}

/** Nothing that sounds until the end may run out of track before: the last whole bars are looped. */
void loopWhatRunsOut (Mix& mix, const Track& from, const SetPlan& plan)
{
    const auto laneOf = [&] (std::string_view name)
    {
        const auto found = std::find_if (mix.outLanes.begin(), mix.outLanes.end(), [name] (auto& l) { return printedLaneName (l.param) == name; });
        return found == mix.outLanes.end() ? nullptr : &*found;
    };

    if (laneOf ("loop") != nullptr) return;

    double needed = mix.bars;
    if (const auto* volume = laneOf ("vol"))
    {
        const auto& c = volume->curve;
        if (! c.steps.empty() && c.steps.back().value <= 0) needed = c.steps.back().endBar;
    }

    const double left = writing::Side (from, plan.item (mix.from), mix.atBar).barsLeft();
    if (left >= needed || left < 1) return;

    const double bars = left >= 4 ? 4 : left >= 2 ? 2 : 1;
    const double at = (std::floor (left / bars) - 1) * bars;
    Lane loop { "loop", { 0, {} }, true };
    if (at > 0) loop.curve.steps.push_back ({ at, at, (float) (bars * 4), Curve::Shape::jump });
    else        loop.curve.first = (float) (bars * 4);
    mix.outLanes.push_back (std::move (loop));
}

/** Puts the lanes by hand back, in place of those that the style has just written. */
void restore (std::vector<Lane>& lanes, std::vector<Lane> byHand)
{
    std::erase_if (lanes, [&] (auto& l)
    {
        return std::any_of (byHand.begin(), byHand.end(), [&] (auto& h) { return printedLaneName (h.param) == printedLaneName (l.param); });
    });

    lanes.insert (lanes.end(), std::make_move_iterator (byHand.begin()), std::make_move_iterator (byHand.end()));
}
}

std::span<const Style> styles()     { return table; }

const Style* findStyle (std::string_view name)
{
    const auto wanted = plain (name);
    if (wanted.empty()) return nullptr;
    const Style* found = nullptr;

    for (const auto& s : table)
    {
        const auto known = plain (s.name);
        if (known == wanted) return &s;
        if (known.find (wanted) == std::string::npos) continue;
        if (found != nullptr) { found = nullptr; break; }
        found = &s;
    }

    if (found != nullptr) return found;
    for (const auto& s : table) if (plain (s.name) == wanted) return &s;
    return nullptr;
}

Status applyStyle (Mix& mix, const SetPlan& plan, const TrackSource& tracks)
{
    const auto name = "x" + std::to_string (mix.id);
    const auto* style = mix.style.empty() ? nullptr : findStyle (mix.style);

    if (style == nullptr && ! mix.style.empty())
    {
        std::string all;
        for (const auto& s : table) all += (all.empty() ? "" : ", ") + std::string (s.name);
        return Error { "no style '" + mix.style + "' for " + name + "; there are " + all };
    }

    if (style != nullptr && mix.bars < style->shortestBars - 1.0e-9)
        return Error { "'" + std::string (style->name) + "' needs at least " + dsp::printNumber (style->shortestBars, 2) + " bars, and "
                       + name + " has " + dsp::printNumber (std::max (0.0, mix.bars), 2) + "; 'cut' and 'echo out' are short" };

    const auto *from = plan.item (mix.from), *to = plan.item (mix.to);
    if (from == nullptr || to == nullptr) return Error { name + " goes from i" + std::to_string (mix.from) + " to i" + std::to_string (mix.to) + ", and one of them isn't in the plan" };
    const auto trackOut = tracks.find (from->track), trackIn = tracks.find (to->track);
    if (trackOut == nullptr || trackIn == nullptr) return Error { "t" + std::to_string (trackOut == nullptr ? from->track : to->track) + " isn't in the library" };

    const auto isWritten = [] (const Lane& l) { return l.isFromStyle; };
    std::erase_if (mix.outLanes, isWritten);
    std::erase_if (mix.inLanes, isWritten);
    if (style == nullptr) return Ok {};

    auto outByHand = std::exchange (mix.outLanes, {}), inByHand = std::exchange (mix.inLanes, {});
    style->write (mix, *trackOut, *trackIn, plan);
    restore (mix.outLanes, std::move (outByHand));
    restore (mix.inLanes, std::move (inByHand));
    loopWhatRunsOut (mix, *trackOut, plan);
    return Ok {};
}
}
