#include "autopilot/Handover.h"
#include "autopilot/Pairing.h"
#include "plan/Compile.h"
#include "plan/Styles.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace spritz::autopilot
{
namespace
{
constexpr std::size_t memory = 10;                  // mixes
constexpr double goodEnough = 25;

bool isOneOf (std::string_view style, std::initializer_list<std::string_view> names)
{
    return std::find (names.begin(), names.end(), style) != names.end();
}

/** Those in which both tracks run on together. Nobody minds hearing them often. */
bool isBlend (std::string_view s)       { return isOneOf (s, { "bass swap", "long blend", "short blend", "drums only", "stem relay" }); }
bool isTrick (std::string_view s)       { return isOneOf (s, { "loop roll", "brake", "spinback", "vocal bridge" }); }
bool isExit (std::string_view s)        { return isTrick (s) || isOneOf (s, { "echo out", "cut", "tempo reset" }); }

/** The last item by itself with the mix that brought it, which is all that the next mix depends on. Sets get
    long, and copying and compiling all of one for each candidate would take most of the time. */
plan::SetPlan tailOf (const plan::SetPlan& plan)
{
    plan::SetPlan tail;
    tail.nextId = plan.nextId;
    if (plan.items.empty()) return tail;

    const auto keep = std::min<std::size_t> (2, plan.items.size());
    tail.items.assign (plan.items.end() - (std::ptrdiff_t) keep, plan.items.end());
    if (const auto* mix = plan.mixInto (tail.items.back().id); mix != nullptr && keep == 2) tail.mixes.push_back (*mix);
    if (keep == 2) if (const auto* mix = plan.mixInto (tail.items.front().id)) tail.items.front().inBar = mix->inBar;
    return tail;
}

plan::Item itemFor (const plan::SetPlan& plan, const Track& track, double inBar, double tempoRatio, int semitones)
{
    plan::Item item;
    item.id = plan.nextId;
    item.track = track.id;
    item.inBar = inBar;
    item.tempoRatio = tempoRatio;
    item.semitones = semitones;
    item.isAutomatic = true;
    item.author = "autopilot";
    return item;
}

/** The first good place for a track to take over, with at least `before` bars in front of it if there is one:
    where its drums are in and it has left the intro. */
double entranceOf (const TrackAnalysis& a, double before)
{
    const double last = barsOf (a) - 8;
    for (auto& s : a.sections)
        if (s.bar >= before && s.bar <= last && s.hasDrums && s.kind != Section::Kind::intro && s.kind != Section::Kind::outro) return s.bar;
    for (const int bar : a.phrases) if (bar >= before && bar <= last) return bar;
    return std::min (before, last);
}

/** What a set suffers from and a single mix doesn't show, in points. */
double flawsOf (const Step& step, const plan::Timeline& timeline, const Track& next, const Leaving& leaving)
{
    constexpr double enough = 105;                  // seconds that should be left of the new track
    const auto& mix = step.mix;
    const auto& a = *next.analysis;
    double points = std::min (12.0, std::abs (mix.atBar + mix.switchBar - leaving.aim) / 2);
    if (step.item.semitones != 0) points += 7;

    // Loops move the place where it takes over, so this is asked of the finished plan.
    const auto *place = timeline.find (step.item.id);
    const auto *change = timeline.findMix (mix.id);
    const double bar = place != nullptr && change != nullptr ? place->trackBeatAt (change->switchBeat + 0.001) / 4 : mix.inBar;
    const auto isHere = [bar] (int phrase) { return std::abs (phrase - bar) < 0.01; };
    if (! a.phrases.empty() && std::none_of (a.phrases.begin(), a.phrases.end(), isHere)) points += 9;

    const double left = a.grid.secondsAt (barsOf (a) * 4) - a.grid.secondsAt (bar * 4);
    return points + std::max (0.0, enough - left) * 0.3;
}
}

void append (plan::SetPlan& plan, Step step)
{
    const bool isFirst = plan.items.empty();
    plan.nextId = std::max ({ plan.nextId, step.item.id + 1, step.mix.id + 1 });
    plan.items.push_back (std::move (step.item));
    if (! isFirst) plan.mixes.push_back (std::move (step.mix));
}

Step openWith (const plan::SetPlan& plan, const Track& track)
{
    const auto& sections = track.analysis->sections;
    const bool hasIntro = ! sections.empty() && sections.front().kind == Section::Kind::intro;
    Step step;
    step.item = itemFor (plan, track, hasIntro ? std::max (0, sections.front().end() - 16) : 0, 1, 0);
    step.item.why = step.why = "opens the set";
    return step;
}

Handover::Handover (const critic::Sources& s, const Autopilot::Suggester& suggest, std::span<const std::string> styles)
    : sources (s), suggester (suggest), recent (styles.rbegin(), styles.rend())
{
    if (recent.size() > memory) recent.resize (memory);
}

/** How little one wants to hear a style again, in points of a suggestion's score. */
double Handover::weariness (std::string_view style) const
{
    const auto lately = std::span (recent).first (std::min<std::size_t> (recent.size(), 5));
    const auto times = std::count (lately.begin(), lately.end(), style);
    const bool isLast = ! recent.empty() && recent.front() == style;

    double points = isBlend (style) ? 3.0 * (double) times : 14.0 * (double) times + (isLast ? 12 : 0);
    if (isBlend (style) && times >= 2) points += 5;

    const auto exits = std::count_if (recent.begin(), recent.end(), [] (auto& s) { return isExit (s); });
    if (isExit (style) && exits * 4 >= (std::ptrdiff_t) recent.size() && exits > 0) points += 10;

    const auto wasLately = [&] (auto isIt) { return std::any_of (recent.begin(), recent.end(), isIt); };
    if (isTrick (style) && wasLately ([] (auto& s) { return isTrick (s); }))        points += 40;
    if (style == "double drop" && wasLately ([] (auto& s) { return s == "double drop"; })) points += 40;
    return points;
}

Result<Handover::Found> Handover::find (const plan::SetPlan& plan, const Track& next, const library::FitParts& fit, const Leaving& leaving,
                                        int renders, const std::function<bool (double)>& keepGoing) const
{
    const auto tail = tailOf (plan);
    critic::SuggestRequest request { tail, (int) tail.items.back().id, next.id, {}, leaving.earliest, leaving.latest, 6, renders };
    const auto suggested = suggester (request, sources, keepGoing);
    if (! suggested) return plain (tail, next, fit, leaving);

    std::optional<Found> best;
    for (auto& s : *suggested)
    {
        // Listening is done to find faults, so one that was found counts, whatever else is good.
        if (s.report.hasFault() || s.mix.atBar < leaving.earliest - 1.0e-6 || s.mix.atBar > leaving.latest + 1.0e-6) continue;

        Found f { { itemFor (tail, next, s.mix.inBar, s.tempoRatio, s.semitones), std::move (s.mix), std::move (s.reason) }, s.score };
        f.step.mix.id = tail.nextId + 1;
        f.step.mix.from = tail.items.back().id;
        f.step.mix.to = f.step.item.id;
        f.step.mix.author = "autopilot";
        f.score -= weariness (f.step.mix.style);

        auto trial = tail;
        append (trial, f.step);
        const auto compiled = plan::compile (trial, sources.tracks, {});
        if (! compiled) continue;

        f.score -= flawsOf (f.step, *compiled->timeline, next, leaving);
        if (f.score >= goodEnough && (! best || f.score > best->score)) best = std::move (f);
    }

    if (best) return std::move (*best);
    return plain (tail, next, fit, leaving);
}

Result<Handover::Found> Handover::plain (const plan::SetPlan& tail, const Track& next, const library::FitParts& fit, const Leaving& leaving) const
{
    const auto& last = tail.items.back();
    const auto track = sources.tracks.find (last.track);
    if (track == nullptr || track->analysis == nullptr) return Error { "t" + std::to_string (last.track) + ", the last track of the plan, isn't known well enough to mix out of" };

    const auto& from = *track->analysis;
    const auto& to = *next.analysis;
    const double ratio = fit.octave, outRatio = last.tempoRatio > 0 ? last.tempoRatio : 1;
    const bool canBlend = fit.tempoIsKnown && std::abs (fit.stretch) <= farthestStretch && std::min (from.gridConfidence, to.gridConfidence) >= 0.6f;
    const bool keysFit = ! fit.keyIsKnown || fit.key >= 0.85f;
    const double end = endOf (last, from);

    struct Way { std::string_view style; double bars, change, score; };
    std::vector<Way> ways;
    if (canBlend && keysFit)
    {
        ways.push_back ({ "bass swap", 16, 8, 45 });
        ways.push_back ({ "filter fade", 16, 8, 40 });
    }
    if (canBlend) ways.push_back ({ "short blend", 8, 4, keysFit ? 42.0 : 30.0 });
    ways.push_back ({ "echo out", 2, 1, 35 });
    if (std::abs (fit.stretch) > farthestStretch) ways.push_back ({ "tempo reset", 4, 4, 34 });
    ways.push_back ({ "loop roll", 4, 4, 28 });
    ways.push_back ({ "cut", 1, 1, 20 });
    ways.push_back ({ "cut", 0, 0, 1 });

    for (auto& w : ways) if (w.bars > 0) w.score -= weariness (w.style);
    std::stable_sort (ways.begin(), ways.end(), [] (auto& a, auto& b) { return a.score > b.score; });

    std::string problem;
    for (auto& w : ways)
    {
        // The switch belongs on the aim; if that is too soon, the mix begins as early as it may.
        plan::Mix mix;
        mix.atBar = std::max (leaving.aim - w.change / outRatio, leaving.earliest);
        if (w.bars > 0) mix.atBar = std::ceil (mix.atBar - 1.0e-6);
        else            mix.atBar = std::min (leaving.aim, end);
        if (mix.atBar + w.change / outRatio > end + 1.0e-6) continue;

        const double entrance = entranceOf (to, w.change / ratio);
        mix.inBar = std::max (0.0, entrance - w.change / ratio);
        mix.bars = w.bars;
        mix.switchBar = w.change;
        mix.style = w.style;
        mix.id = tail.nextId + 1;
        mix.from = last.id;
        mix.to = tail.nextId;
        mix.author = "autopilot";

        Step step { itemFor (tail, next, mix.inBar, ratio, 0), std::move (mix), {} };
        auto trial = tail;
        append (trial, step);
        auto status = plan::applyStyle (trial.mixes.back(), trial, sources.tracks);
        if (status)
        {
            step.mix = trial.mixes.back();
            const auto compiled = plan::compile (trial, sources.tracks, {});
            if (compiled) return Found { std::move (step), std::max (1.0, w.score) };
            problem = compiled.error().message;
        }
        else problem = status.error().message;
    }

    return Error { "nothing leads out of i" + std::to_string (last.id) + ": " + (problem.empty() ? "it is over by then" : problem) };
}
}
