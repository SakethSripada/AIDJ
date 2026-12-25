#include "critic/checks/Checks.h"
#include "dsp/core/Numbers.h"
#include "plan/Notation.h"
#include "plan/Styles.h"
#include <algorithm>
#include <cmath>

namespace spritz::critic
{
namespace
{
constexpr double audible = 0.01;                // -20 dB of what the track has there

/** Whether a side is heard in a beat of the scene, more than as a trace. */
bool isHeard (const Heard& h, const SideLevels& side, std::size_t i)
{
    return side.heard[i].loudness > audible * side.own[i].loudness && side.heard[i].loudness > audible * h.master[i].loudness && toLufs (side.heard[i].loudness) > -50;
}

int beatsTogether (const Heard& h, double& first, double& last)
{
    int beats = 0;
    for (std::size_t i = 0; i < (std::size_t) h.beats(); ++i)
        if (const double beat = h.beatOf ((int) i); beat >= 0 && beat < h.scene.end && isHeard (h, h.out, i) && isHeard (h, h.in, i))
        {
            if (beats++ == 0) first = beat;
            last = beat + 1;
        }
    return beats;
}

/** From -half to half. */
double wrapped (double x, double whole)         { return x - whole * std::round (x / whole); }

/** Bars from the nearest start of a phrase, less than 0 before it. 0 if none are known. */
double barsFromPhrase (const TrackAnalysis& a, double bar)
{
    if (a.phrases.empty()) return 0;
    // The end of the last phrase is as good a place to leave as the start of another.
    double best = bar - a.bars;
    for (const int p : a.phrases)
        if (std::abs (bar - p) < std::abs (best)) best = bar - p;
    return best;
}

float structureConfidence (const TrackAnalysis& a)
{
    float lowest = 1;
    for (const auto& s : a.sections) lowest = std::min (lowest, s.confidence);
    return lowest;
}

std::string beatsOf (double x)                  { return dsp::printNumber (x, 2) + (x == 1 ? " beat" : " beats"); }

/** Whether a track leaves its own time, in a loop or under a hand on the platter. */
bool leavesTime (const std::vector<plan::Lane>& lanes)
{
    return std::any_of (lanes.begin(), lanes.end(), [] (auto& l) { const auto name = plan::printedLaneName (l.param); return name == "loop" || name == "shift" || name == "platter"; });
}
}

Judgment beatOffset (const Evidence& e)
{
    // A singer isn't a drum: how far the words lie from the beat says nothing about the grid.
    const auto* layer = e.scene.isLayer() ? e.scene.plan.layer (e.scene.mix.to) : nullptr;
    if (layer != nullptr && layer->stems == maskOf (Stem::vocals)) return {};

    if (! e.timing.offset || e.timing.offset->likeness < 0.12) return {};
    const auto& o = *e.timing.offset;
    double first = 0, last = 0;
    const int together = beatsTogether (e.heard, first, last);

    // Where the tracks don't meet, a beat that is off is a stumble and not a gallop.
    auto j = judged ("beat offset", Aspect::beat, std::abs (o.milliseconds), { 12, together < 4 ? 1000.0 : 22.0 });
    j.finding.value = o.milliseconds;
    const auto size = dsp::printNumber (std::abs (o.milliseconds), 0) + " ms";
    if (j.finding.level == Finding::Level::fine)
    {
        j.finding.text = size;
        return j;
    }

    j.finding.startBar = o.startBeat / 4;
    j.finding.endBar = o.endBeat / 4;
    const bool isLate = o.milliseconds > 0;
    j.finding.text = "the beats of the new track are " + size + (isLate ? " late" : " early") + ", so both are heard as a flam";
    j.finding.advice = "correct the grid of t" + std::to_string (e.scene.in.item->track) + " or t" + std::to_string (e.scene.out.item->track)
                     + ", or use a mix without both beats, such as 'echo out'";
    if (together < 4) j.finding.text = "the beat stumbles by " + size + " where the tracks change";
    return j;
}

Judgment downbeatOffset (const Evidence& e)
{
    const auto& s = e.scene;
    const double at = s.start + s.change;
    const double a = s.out.trackBeatAt (at) * s.out.item->tempoRatio, b = s.in.trackBeatAt (at) * s.in.item->tempoRatio;
    const double planned = leavesTime (s.mix.outLanes) ? 0 : wrapped (a - b, 4);

    if (std::abs (planned) > 0.05)
    {
        auto j = judged ("downbeat offset", Aspect::beat, std::abs (planned), { 0.05, 0.1 });
        j.finding.startBar = s.change / 4;
        j.finding.endBar = std::max (s.change + 4, s.end) / 4;
        j.finding.text = "the bars don't start together: the new track is " + beatsOf (std::abs (planned)) + (planned > 0 ? " late" : " early");
        j.finding.advice = "enter it at bar " + plan::printBar (s.mix.inBar + planned / s.in.item->tempoRatio / 4) + " instead of " + plan::printBar (s.mix.inBar);
        return j;
    }

    // The grids agree, but one of them may count from the wrong beat.
    if (! e.timing.offset) return {};
    // In straight music two beats are as good as none, so this never says more than that something may be wrong.
    constexpr Limits limits { 0.2, 0.6 };
    auto j = judged ("downbeat offset", Aspect::beat, std::min (e.timing.backbeatGain, 0.5), limits);
    if (j.finding.level == Finding::Level::fine)
    {
        j.finding.value = 0;
        j.finding.text = "bars start together";
        return j;
    }

    const int beats = e.timing.backbeatShift;
    j.finding.value = beats;
    j.finding.endBar = s.end / 4;
    j.finding.text = "the backbeats don't meet: the rhythms fit better with the new track " + (beats == 3 ? std::string ("1 beat later") : std::to_string (beats) + (beats == 1 ? " beat" : " beats") + " earlier");
    j.finding.advice = "check where bar 1 of t" + std::to_string (s.out.item->track) + " and t" + std::to_string (s.in.item->track) + " is, or enter at bar "
                     + plan::printBar (s.mix.inBar + (beats == 3 && s.mix.inBar >= 0.25 ? -0.25 : beats * 0.25));
    return j;
}

Judgment phraseOffset (const Evidence& e)
{
    const auto& s = e.scene;
    const double at = s.start + s.change;
    if (s.out.analysis().phrases.empty() && s.in.analysis().phrases.empty()) return {};

    // A loop has a phrase of its own.
    const double out = leavesTime (s.mix.outLanes) ? 0 : barsFromPhrase (s.out.analysis(), s.out.trackBeatAt (at) / 4);
    const double in = barsFromPhrase (s.in.analysis(), s.in.trackBeatAt (at) / 4);
    const double offOut = std::abs (out), offIn = std::abs (in);
    const double worst = std::max (offOut, offIn);
    const bool isHalfPhrase = std::abs (std::remainder (offOut, 4)) < 0.3 && std::abs (std::remainder (offIn, 4)) < 0.3;
    const bool isKnown = std::min (structureConfidence (s.out.analysis()), structureConfidence (s.in.analysis())) >= 0.5f;

    auto j = judged ("phrase offset", Aspect::form, worst < 0.3 ? 0 : isHalfPhrase || ! isKnown ? 4 : 8, { 0.3, 6 });
    j.finding.value = worst;
    if (j.finding.level == Finding::Level::fine)
    {
        j.finding.text = "phrases meet at the switch";
        return j;
    }

    const bool isOut = offOut > offIn;
    const double off = isOut ? out : in;
    j.finding.startBar = s.change / 4;
    j.finding.endBar = s.change / 4 + 1;
    j.finding.text = std::string ("at the switch, bar ") + barAt (s.change) + ", the " + (isOut ? "old" : "new") + " track is " + dsp::printNumber (std::abs (off), 2)
                   + (std::abs (off) == 1 ? " bar" : " bars") + (off > 0 ? " after" : " before") + " the start of a phrase";

    // Moving the start of the mix moves what is heard at the switch by the same amount.
    j.finding.advice = isOut ? "begin the mix at bar " + plan::printBar (s.mix.atBar - out) + " of i" + std::to_string (s.mix.from) + " instead of " + plan::printBar (s.mix.atBar)
                             : s.mix.inBar - in >= -0.01 ? "enter i" + std::to_string (s.mix.to) + " at bar " + plan::printBar (s.mix.inBar - in) + " instead of " + plan::printBar (s.mix.inBar)
                                                          : "enter i" + std::to_string (s.mix.to) + " at bar " + plan::printBar (s.mix.inBar - in + 8) + " instead of " + plan::printBar (s.mix.inBar);
    return j;
}

Judgment stretch (const Evidence& e)
{
    const auto& s = e.scene;
    const Side* who = &s.in;
    double worst = 0, first = 0, last = 0;

    for (const auto* side : { &s.out, &s.in })
    {
        const auto& levels = side == &s.out ? e.heard.out : e.heard.in;
        const double own = side->analysis().grid.bpm() * side->item->tempoRatio;
        // Nobody hears it in fewer beats than this, as when a tempo jumps under an echo.
        constexpr std::size_t enough = 4;
        std::vector<std::pair<double, double>> changes;                     // and the beats at which they are heard
        for (std::size_t i = 0; i < (std::size_t) e.heard.beats(); ++i)
            if (levels.own[i].loudness > 0 && isHeard (e.heard, levels, i))
            {
                const double beat = e.heard.beatOf ((int) i);
                changes.emplace_back (s.tempo().bpmAt (s.tempo().frameAt (s.start + beat + 0.5)) / own - 1, beat);
            }
        if (changes.size() < enough) continue;

        auto sorted = changes;
        std::sort (sorted.begin(), sorted.end(), [] (auto& a, auto& b) { return std::abs (a.first) > std::abs (b.first); });
        const double most = sorted[enough - 1].first;
        double start = sorted[0].second, end = start;
        for (std::size_t i = 0; i < enough; ++i) start = std::min (start, sorted[i].second);
        for (const auto& [change, beat] : changes) if (std::abs (change) > std::abs (most) - 0.002) { start = std::min (start, beat); end = std::max (end, beat + 1); }

        if (std::abs (most) > std::abs (worst)) { worst = most; first = start; last = end; who = side; }
    }

    // Over a break without a beat the tempo may do more.
    const auto* style = plan::findStyle (s.mix.style);
    const bool isFree = style != nullptr && style->tempo == plan::TempoMove::during;
    const Limits limits = ! who->item->keyLock ? Limits { 3, 6 } : isFree ? Limits { 9, 14 } : Limits { 6, 9 };
    const double percent = std::abs (worst) * 100;
    auto j = judged ("stretch", Aspect::beat, percent, limits);
    j.finding.value = worst * 100;
    const auto amount = dsp::printNumber (percent, 1) + "%";
    if (j.finding.level == Finding::Level::fine)
    {
        j.finding.text = amount;
        return j;
    }

    j.finding.startBar = first / 4;
    j.finding.endBar = last / 4;
    j.finding.text = "i" + std::to_string (who->item->id) + " plays " + amount + (worst > 0 ? " faster" : " slower") + " than it was made, " + barsFrom (first, last);
    j.finding.advice = "use 'echo out', 'cut' or 'tempo reset', which change the tempo where nothing has to follow";
    return j;
}

Judgment tooLong (const Evidence& e)
{
    double first = 0, last = 0;
    const int beats = beatsTogether (e.heard, first, last);
    auto j = judged ("too long", Aspect::form, beats, { 136, 200 });
    if (j.finding.level == Finding::Level::fine)
    {
        j.finding.text = beats == 0 ? "never both at once" : "both for " + inBars (beats);
        return j;
    }

    j.finding.startBar = first / 4;
    j.finding.endBar = last / 4;
    j.finding.text = "both tracks play for " + inBars (beats) + ", " + barsFrom (first, last);
    j.finding.advice = "make it 32 bars or shorter: len=32";
    return j;
}
}
