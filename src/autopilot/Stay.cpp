#include "autopilot/Stay.h"
#include "autopilot/Pairing.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace spritz::autopilot
{
namespace
{
constexpr double shortestStay = 90, longestStay = 240;      // seconds
constexpr double roomAfter = 12;                            // bars, for the second half of a mix

/** Strong tracks say what they have to say sooner, and quiet ones need time. */
double usualSeconds (const TrackAnalysis& a, TrackId id, std::uint32_t seed)
{
    const double base = std::clamp (205.0 - 9 * a.energy, 120.0, 195.0);
    const auto scatter = (double) ((((std::uint64_t) id + 1) * 0x9e3779b97f4a7c15ull ^ (std::uint64_t) seed * 0xff51afd7ed558ccdull) >> 40) * 0x1p-24;
    return base * (0.88 + 0.24 * scatter);
}

bool isSungAt (const TrackAnalysis& a, double beat)
{
    return std::any_of (a.vocals.begin(), a.vocals.end(), [beat] (auto& v) { return v.start < beat - 0.5 && v.end > beat + 0.5; });
}

/** What speaks for leaving at a bar, apart from the time. */
double valueOf (const TrackAnalysis& a, double entry, double bar)
{
    float best = 0;
    for (auto& s : a.sections) best = std::max (best, s.energy);

    double value = isSungAt (a, bar * 4) ? -0.5 : 0.0;
    bool hadTheBest = a.sections.empty();

    for (auto& s : a.sections)
    {
        const bool isStrong = s.energy >= best - 1;
        if (isStrong && s.bar >= entry - 8 && s.end() <= bar + 1) hadTheBest = true;

        if (s.end() == bar) value += isStrong ? 0.8 : 0.4;
        if (s.bar == bar && (s.kind == Section::Kind::breakdown || s.kind == Section::Kind::outro)) value += 0.25;
        // The start of a drop is a promise. Nobody leaves there.
        if (s.bar == bar && s.kind == Section::Kind::drop && bar > entry) value -= 0.5;
    }

    return hadTheBest ? value : value - 0.7;
}
}

std::optional<Leaving> whenToLeave (const plan::SetPlan& plan, const plan::Item& item, const Track& track, const Wish& wish, double earliestBar)
{
    const auto& a = *track.analysis;
    const double ratio = item.tempoRatio > 0 ? item.tempoRatio : 1;
    const auto* in = plan.mixInto (item.id);

    const double end = endOf (item, a);
    const double entry = in != nullptr ? in->inBar + in->switchBar / ratio : item.inBar;
    const double arrived = in != nullptr ? in->inBar + in->bars / ratio : item.inBar;
    if (earliestBar > end) return {};

    const double barsPerSecond = a.grid.bpm() / 240;
    const bool isGiven = wish.barsPerTrack > 0;
    const double usual = isGiven ? wish.barsPerTrack / ratio : usualSeconds (a, track.id, wish.seed) * barsPerSecond;
    const double least = isGiven ? usual * 0.75 : shortestStay * barsPerSecond;
    const double most = isGiven ? usual * 1.35 : longestStay * barsPerSecond;

    // Rounds that have been put in to win time count as time that it has been heard.
    double looped = 0;
    for (auto& l : item.loops) if (l.bar >= entry) looped += l.bars * (l.times - 1);

    const double first = std::max ({ earliestBar, std::min (arrived, end), entry + least - looped });
    const double last = std::min (end, std::max (entry + most - looped, first + 16));

    std::vector<double> places;
    for (const int bar : a.phrases) places.push_back (bar);
    for (auto& s : a.sections) places.push_back (s.end());
    if (places.empty()) for (double bar = 8; bar < end; bar += 8) places.push_back (bar);

    const auto isSkipped = [&] (double bar) { return std::any_of (item.skips.begin(), item.skips.end(), [bar] (auto& s) { return bar > s.fromBar && bar < s.toBar; }); };

    double best = -std::numeric_limits<double>::infinity(), aim = -1;
    for (const double bar : places)
    {
        if (bar < first || bar > last || isSkipped (bar)) continue;
        const double value = valueOf (a, entry, bar) - 1.5 * std::abs (bar - entry + looped - usual) / usual - (end - bar < 8 ? 0.3 : 0.0);
        if (value > best) { best = value; aim = bar; }
    }

    // It has been decided before, if it was the autopilot that put the track there.
    if (item.isAutomatic && item.outBar > 0 && item.outBar - roomAfter >= std::max (earliestBar, arrived)) aim = item.outBar - roomAfter;

    // Not enough is left for that: as late as there is room for a mix, or as soon as it's allowed, on a bar of its own.
    const double soonest = std::min (std::ceil (std::max (earliestBar, std::min (arrived, end))), end);
    if (aim < 0)
    {
        aim = soonest;
        for (const double bar : places) if (bar > aim && bar <= std::min (end - 4, first) && ! isSkipped (bar)) aim = bar;
    }

    const double allowed = std::max (earliestBar, std::min (arrived, aim));
    return Leaving { aim, std::max (allowed, aim - 16 / ratio), std::min (end, aim + 4) };
}

double endOf (const plan::Item& item, const TrackAnalysis& a)
{
    return item.outBar > 0 && ! item.isAutomatic ? std::min (item.outBar, barsOf (a)) : barsOf (a);
}

void keepShort (const plan::SetPlan& planWithIt, plan::Item& item, const Track& track, const Wish& wish)
{
    const auto leaving = whenToLeave (planWithIt, item, track, wish, 0);
    if (leaving && leaving->aim + roomAfter < barsOf (*track.analysis)) item.outBar = leaving->aim + roomAfter;
}
}
