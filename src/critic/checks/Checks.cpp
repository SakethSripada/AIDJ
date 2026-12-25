#include "critic/checks/Checks.h"
#include "dsp/core/Numbers.h"
#include "plan/Notation.h"
#include "plan/Styles.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace spritz::critic
{
Evidence::Evidence (const Scene& s)
    : scene (s), heard (s), timing (measureTiming (heard)), harmony (measureHarmony (heard)), voices (measureVoices (heard))
{
}

Finding::Level levelFor (double value, Limits l)
{
    return value > l.bad ? Finding::Level::fault : value > l.good ? Finding::Level::warning : Finding::Level::fine;
}

double qualityFor (double value, Limits l)
{
    if (value <= l.good) return 1;
    if (value <= l.bad) return 1 - 0.5 * (value - l.good) / (l.bad - l.good);
    return std::max (0.0, 0.5 - 0.5 * (value - l.bad) / l.bad);
}

Judged judged (std::string id, Aspect aspect, double value, Limits limits)
{
    Judged j;
    j.finding.id = std::move (id);
    j.finding.value = value;
    j.finding.level = levelFor (value, limits);
    j.quality = qualityFor (value, limits);
    j.aspect = aspect;
    return j;
}

std::string barAt (double beat)                 { return plan::printBar (std::round (beat) / 4); }

std::string barsFrom (double start, double end)
{
    return std::round (end) - std::round (start) < 1 ? "at bar " + barAt (start) : "from bar " + barAt (start) + " to " + barAt (end);
}

std::string inBars (double beats)
{
    if (beats < 3.5) return dsp::printNumber (beats, 1) + (std::abs (beats - 1) < 0.05 ? " beat" : " beats");
    return dsp::printNumber (beats / 4, 1) + (std::abs (beats - 4) < 0.2 ? " bar" : " bars");
}

bool holdsBack (const Scene& scene)
{
    const auto* style = plan::findStyle (scene.mix.style);
    if (style == nullptr) return false;
    constexpr std::array<std::string_view, 7> names { "breakdown swap", "drum bridge", "drop swap", "vocal bridge", "loop roll", "tempo reset", "brake" };
    return std::find (names.begin(), names.end(), style->name) != names.end();
}

namespace
{
/** One fault is often heard as several. The cure of the first cures the second, so only the first is told. */
struct Consequence
{
    std::string_view cause, effect;
    bool isCertain = false;                     // otherwise whichever is worse counts as the cause
};

constexpr std::array consequences {
    Consequence { "silence", "energy hole", true }, Consequence { "silence", "bass gap", true }, Consequence { "silence", "loudness step", true },
    Consequence { "silence", "cut tail", true }, Consequence { "silence", "beat offset", true },
    Consequence { "energy hole", "bass gap" }, Consequence { "bass gap", "energy hole" },
    Consequence { "energy hole", "loudness step" }, Consequence { "loudness step", "energy hole" },
    Consequence { "bass gap", "loudness step", true }, Consequence { "loudness step", "clipping" },
    Consequence { "downbeat offset", "phrase offset", true }, Consequence { "stretch", "beat offset", true },
};

/** `all` begins with the worst. */
void removeConsequences (std::vector<Judged>& all)
{
    const auto isProblem = [] (const Judged& j) { return j.finding.level != Finding::Level::fine && ! j.finding.isIntended; };
    constexpr double bars = 4;                  // they needn't be measured at the same place

    for (const auto& c : consequences)
    {
        const auto find = [&] (std::string_view id) { return std::find_if (all.begin(), all.end(), [&] (auto& j) { return j.finding.id == id && isProblem (j); }); };
        const auto cause = find (c.cause), effect = find (c.effect);
        if (cause == all.end() || effect == all.end() || (! c.isCertain && effect < cause)) continue;

        const auto &a = cause->finding, &b = effect->finding;
        if (b.endBar >= a.startBar - bars && b.startBar <= a.endBar + bars) all.erase (effect);
    }
}
}

std::vector<Judged> judge (const Evidence& e)
{
    using Check = Judgment (*) (const Evidence&);
    const std::vector<Check> forMixes { beatOffset, downbeatOffset, phraseOffset, stretch, tooLong, vocalClash, voiceCut, bassClash, bassGap, keyClash, mud,
                                        loudnessStep, energyHole, silence, clipping, cutTail };
    const std::vector<Check> forLayers { beatOffset, downbeatOffset, stretch, vocalClash, voiceCut, bassClash, keyClash, mud, balance, clipping };

    std::vector<Judged> all;
    for (const auto check : e.scene.isLayer() ? forLayers : forMixes)
        if (auto j = check (e))
        {
            if (e.scene.isLayer() && j->finding.level != Finding::Level::fine) j->finding.advice = layerAdvice (e, j->finding);
            const auto& intended = e.scene.mix.intended;
            j->finding.isIntended = std::find (intended.begin(), intended.end(), j->finding.id) != intended.end();
            j->finding.startBar = std::round (j->finding.startBar * 4) / 4;
            j->finding.endBar = std::round (j->finding.endBar * 4) / 4;
            all.push_back (std::move (*j));
        }

    std::stable_sort (all.begin(), all.end(), [] (auto& a, auto& b)
    {
        const auto rank = [] (const Judged& j) { return std::pair (j.finding.isIntended ? Finding::Level::fine : j.finding.level, 1 - j.quality); };
        return rank (a) > rank (b);
    });
    removeConsequences (all);
    return all;
}
}
