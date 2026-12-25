#include "critic/checks/Checks.h"
#include "dsp/core/Numbers.h"
#include "plan/Styles.h"
#include <algorithm>
#include <cmath>

namespace spritz::critic
{
namespace
{
/** Third octaves in which both tracks are about equally loud and that matter for the whole, 0 to 1. */
double crowding (const Spectrum& a, const Spectrum& b)
{
    double loudest = 0, all = 0, crowded = 0;
    for (std::size_t i = 0; i < a.bands.size(); ++i) loudest = std::max (loudest, a.bands[i] + b.bands[i]);
    if (loudest <= 0) return 0;

    for (std::size_t i = 0; i < a.bands.size(); ++i)
    {
        const double x = a.bands[i], y = b.bands[i];
        all += x + y;
        if (std::max (x, y) < 4 * std::min (x, y) && x + y > 0.032 * loudest) crowded += x + y;
    }
    return crowded / all;
}

/** What at least `bars` bars of a list reach, and where the first and last of them are. */
struct Reached { double value = 0; int first = 0, last = 0; };

Reached reachedFor (const std::vector<double>& bars, std::size_t count)
{
    Reached r;
    if (bars.size() < count) return r;
    auto sorted = bars;
    std::sort (sorted.rbegin(), sorted.rend());
    r.value = sorted[count - 1];

    bool isFirst = true;
    for (std::size_t i = 0; i < bars.size(); ++i)
        if (bars[i] >= r.value && bars[i] > 0)
        {
            if (isFirst) r.first = (int) i;
            isFirst = false;
            r.last = (int) i + 1;
        }
    return r;
}

std::string keyText (const Side& s)
{
    return s.analysis().key ? s.analysis().key->transposed (s.item->semitones).camelot() : "?";
}

std::string melodyLane (const Side& s, const char* side)        { return std::string (side) + (s.hasStems() ? ".other" : ".mid"); }
}

Judgment keyClash (const Evidence& e)
{
    const auto& s = e.scene;
    const auto &a = s.out.analysis(), &b = s.in.analysis();
    const bool knowsKeys = a.key && b.key && std::min (a.keyConfidence, b.keyConfidence) > 0.35f;
    const bool fits = knowsKeys && isCompatible (a.key->transposed (s.out.item->semitones), b.key->transposed (s.in.item->semitones));

    // Analysis can be wrong about keys, so what is heard decides, but it takes less to believe it if both agree.
    constexpr int fewest = 3;
    const auto& h = e.harmony;
    const double value = h.bars >= fewest ? h.strangeness : 0;
    auto j = judged ("key clash", Aspect::harmony, value, fits ? Limits { 0.62, 0.8 } : knowsKeys ? Limits { 0.42, 0.55 } : Limits { 0.5, 0.6 });
    const auto keys = keyText (s.out) + " and " + keyText (s.in);
    if (j.finding.level == Finding::Level::fine)
    {
        j.finding.text = keys + (value > 0 ? fits || ! knowsKeys ? " fit" : " share most notes" : " aren't heard together");
        return j;
    }

    const double first = h.first * 4 + s.firstBeat, last = h.last * 4 + s.firstBeat;
    j.finding.startBar = first / 4;
    j.finding.endBar = last / 4;
    j.finding.text = "the notes rub against each other " + barsFrom (first, last) + ", " + keys;

    const auto shift = knowsKeys && ! fits ? shiftToMatch (b.key->transposed (s.in.item->semitones), a.key->transposed (s.out.item->semitones), 1) : std::nullopt;
    const auto apart = "turn " + melodyLane (s.in, "in") + " off until " + barAt (s.change) + " and " + melodyLane (s.out, "out") + " off from there";
    j.finding.advice = apart + (shift ? ", or shift i" + std::to_string (s.mix.to) + " by " + std::to_string (s.in.item->semitones + *shift) + " st" : ", or use 'drum bridge' or 'echo out'");
    return j;
}

Judgment mud (const Evidence& e)
{
    const auto& h = e.heard;
    std::vector<double> bars;
    for (int bar = 0; bar < e.scene.bars(); ++bar)
    {
        const double beat = h.beatOf (bar * 4);
        const auto a = Heard::mean (h.out.heard, bar * 4, bar * 4 + 4), b = Heard::mean (h.in.heard, bar * 4, bar * 4 + 4);
        bars.push_back (beat >= 0 && beat < e.scene.end ? crowding (a, b) : 0);
    }

    const auto crowd = reachedFor (bars, 4);
    const auto* style = plan::findStyle (e.scene.mix.style);
    // A layer is there to be heard together with what is below it.
    const bool isFullOnPurpose = style != nullptr && style->name == "double drop";
    auto j = judged ("mud", Aspect::level, crowd.value, isFullOnPurpose || e.scene.isLayer() ? Limits { 0.8, 0.95 } : Limits { 0.6, 0.8 });
    if (j.finding.level == Finding::Level::fine)
    {
        j.finding.text = crowd.value < 0.05 ? "the tracks leave each other room" : dsp::printNumber (crowd.value * 100, 0) + "% crowded";
        return j;
    }

    const double first = crowd.first * 4 + e.scene.firstBeat, last = crowd.last * 4 + e.scene.firstBeat;
    j.finding.startBar = first / 4;
    j.finding.endBar = last / 4;
    j.finding.text = "both tracks fill the same range at the same level " + barsFrom (first, last) + ", which blurs them";
    j.finding.advice = "keep in.mid at -12 until " + barAt (e.scene.change) + ", and take out.mid down to -12 from there";
    return j;
}
}
