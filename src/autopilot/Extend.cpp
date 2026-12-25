#include "autopilot/Autopilot.h"
#include "autopilot/Pairing.h"
#include <algorithm>
#include <cmath>

namespace spritz::autopilot
{
namespace
{
constexpr double boredom = 32;                      // bars of the same phrase, then another one is due

struct Phrase { double bar = 0, bars = 0, quality = 0; };

/** How good some bars are to repeat: without a voice, with a groove, and the same from start to end. */
double qualityOf (const TrackAnalysis* a, double bar, double bars)
{
    double quality = bars >= 8 ? 0.3 : bars >= 4 ? 0.15 : 0.0;
    if (a == nullptr) return quality;

    double sung = 0;
    for (auto& v : a->vocals) sung += std::max (0.0, std::min (v.end, (bar + bars) * 4) - std::max (v.start, bar * 4));
    if (sung > 0) quality -= 2 + sung / (bars * 4);

    for (auto& s : a->sections)
    {
        if (s.end() <= bar || s.bar >= bar + bars) continue;
        const double part = (std::min<double> (s.end(), bar + bars) - std::max<double> (s.bar, bar)) / bars;
        quality += part * ((s.hasDrums ? 0.8 : 0.0) + (s.hasBass ? 0.3 : 0.0) + (s.kind == Section::Kind::build ? -0.6 : 0.0));
        if (part < 0.99) quality -= 0.3;
    }

    float low = 10, high = 1;
    for (auto i = (std::size_t) std::max (0.0, bar); i < a->barEnergy.size() && (double) i < bar + bars; ++i)
    {
        low = std::min (low, a->barEnergy[i]);
        high = std::max (high, a->barEnergy[i]);
    }
    if (high > low) quality -= 0.1 * (high - low);
    return quality;
}

bool overlaps (double bar, double bars, double otherBar, double otherBars)  { return bar < otherBar + otherBars && otherBar < bar + bars; }

/** Everything between two bars that could be repeated, best first. */
std::vector<Phrase> phrasesOf (const Track& track, const plan::Item& item, double first, double last)
{
    const auto* a = track.analysis.get();
    std::vector<double> starts;
    if (a != nullptr) for (const int bar : a->phrases) if (bar >= first) starts.push_back (bar);
    for (double bar = std::ceil (first); bar < last; bar += 4) starts.push_back (bar);

    std::vector<Phrase> found;
    for (const double bar : starts)
        for (const double bars : { 8.0, 4.0, 2.0, 1.0 })
        {
            if (bar + bars > last) continue;
            const bool isSkipped = std::any_of (item.skips.begin(), item.skips.end(), [&] (auto& s) { return overlaps (bar, bars, std::min (s.fromBar, s.toBar), std::abs (s.toBar - s.fromBar)); });
            const bool isLooped = std::any_of (item.loops.begin(), item.loops.end(), [&] (auto& l) { return overlaps (bar, bars, l.bar, l.bars); });
            if (! isSkipped && ! isLooped) found.push_back ({ bar, bars, qualityOf (a, bar, bars) });
        }

    std::stable_sort (found.begin(), found.end(), [] (auto& x, auto& y) { return x.quality > y.quality; });
    return found;
}
}

bool Autopilot::extend (plan::SetPlan& plan, const TrackSource& tracks, double fromBar, double bars, int id)
{
    auto* item = id != 0 ? plan.item (id) : plan.items.empty() ? nullptr : &plan.items.back();
    const auto track = item != nullptr ? tracks.find (item->track) : nullptr;
    if (track == nullptr) return false;
    if (! (bars > 0)) return true;

    const auto* in = plan.mixInto (item->id);
    const auto* out = plan.mixOutOf (item->id);
    const double ratio = item->tempoRatio > 0 ? item->tempoRatio : 1, entry = in != nullptr ? in->inBar : item->inBar;
    double needed = bars / ratio;

    // Without beats the compiler counts two of them a second, and so does this.
    double end = track->analysis != nullptr ? barsOf (*track->analysis) : 0;
    if (end <= 0) end = std::floor (track->seconds / 2);
    if (out == nullptr && item->isAutomatic && item->outBar > 0 && item->outBar < end)
    {
        // The autopilot meant to leave before the track is over, so there is more of it. That is better than any loop.
        const double before = item->outBar;
        item->outBar = std::min (end, before + std::ceil (needed / 8) * 8);
        needed -= item->outBar - before;
        if (needed <= 0) return true;
    }
    if (item->outBar > 0) end = std::min (end, item->outBar);
    if (out != nullptr) end = std::min (end, out->atBar);
    if (end <= entry) return false;

    // Only what is still to come can be repeated. With less than a bar left, that is the bar it is in.
    const double first = std::max (entry, fromBar);
    auto phrases = phrasesOf (*track, *item, first, end);

    double missing = needed;
    std::vector<Phrase> chosen;
    const auto wanted = (std::size_t) std::ceil (needed / boredom);
    for (auto& p : phrases)
    {
        if (chosen.size() >= wanted) break;
        const bool isFree = std::none_of (chosen.begin(), chosen.end(), [&] (auto& c) { return overlaps (p.bar, p.bars, c.bar, c.bars); });
        if (isFree && (chosen.empty() || p.quality > chosen.front().quality - 1)) chosen.push_back (p);
    }

    for (std::size_t i = 0; i < chosen.size(); ++i)
    {
        const double share = missing / (double) (chosen.size() - i);
        const int rounds = std::clamp ((int) std::ceil (share / chosen[i].bars - 1.0e-9), 1, 999);
        item->loops.push_back ({ chosen[i].bar, chosen[i].bars, rounds + 1 });
        missing -= rounds * chosen[i].bars;
        if (missing <= 0) break;
    }

    if (chosen.empty())
    {
        // Nothing new is left: go on with a loop that is still to come or running, or repeat the end.
        const auto running = std::find_if (item->loops.rbegin(), item->loops.rend(), [&] (auto& l) { return l.bar + l.bars > fromBar && l.bar + l.bars <= end; });
        if (running != item->loops.rend()) running->times = std::min (1000, running->times + (int) std::ceil (needed / running->bars));
        else
        {
            const double length = std::min (end - entry, 4.0);
            item->loops.push_back ({ end - length, length, std::clamp ((int) std::ceil (needed / length), 1, 999) + 1 });
        }
    }

    std::stable_sort (item->loops.begin(), item->loops.end(), [] (auto& a, auto& b) { return a.bar < b.bar; });
    return true;
}
}
