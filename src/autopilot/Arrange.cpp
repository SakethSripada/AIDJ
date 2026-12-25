#include "autopilot/Autopilot.h"
#include "autopilot/Choice.h"
#include "autopilot/Energy.h"
#include "autopilot/Handover.h"
#include "autopilot/Heard.h"
#include "autopilot/Order.h"
#include "autopilot/Pairing.h"
#include "autopilot/Stay.h"
#include "dsp/core/Numbers.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace spritz::autopilot
{
namespace
{
constexpr std::size_t most = 1000;

/** What it costs to go from track to track, and to have a track at a place. Steps are the logarithm of how
    well they fit, so that one bad mix weighs more than two that are just not perfect. */
OrderProblem problemOf (const std::vector<TrackRef>& tracks, const Wish& wish)
{
    OrderProblem p;
    p.count = tracks.size();
    p.steps.resize (p.count * p.count);
    p.places.resize (p.count * p.count);

    std::vector<library::Side> sides;
    std::vector<std::string> artists;
    std::vector<float> energies;
    for (auto& t : tracks)
    {
        sides.push_back (sideAs (*t));
        artists.push_back (dsp::lowerCase (t->artist));
        energies.push_back (t->analysis->energy);
    }

    for (std::size_t a = 0; a < p.count; ++a)
        for (std::size_t b = 0; b < p.count; ++b)
        {
            if (a == b) continue;
            const auto fit = weighInSet (sides[a], sides[b]);
            double cost = -2 * std::log (std::max (0.02, harmonyOf (fit)));
            if (! artists[a].empty() && artists[a] == artists[b]) cost += 1.5;
            p.steps[a * p.count + b] = (float) cost;
        }

    // Two versions of a song in a row are one song that doesn't end.
    std::unordered_map<std::string, std::vector<std::size_t>> songs;
    for (std::size_t t = 0; t < p.count; ++t)
        if (auto song = plan::songOf (*tracks[t]); ! song.empty()) songs[std::move (song)].push_back (t);
    int kind = 0;
    for (auto& [song, versions] : songs)
    {
        if (versions.size() < 2) continue;
        p.kinds.resize (p.count);
        ++kind;
        for (const auto t : versions) p.kinds[t] = kind;
    }

    const auto targets = wish.energy.empty() ? arcOver (energies) : spread (wish.energy, p.count);
    for (std::size_t t = 0; t < p.count; ++t)
    {
        const bool isRequested = std::find (wish.requested.begin(), wish.requested.end(), tracks[t]->id) != wish.requested.end();
        for (std::size_t place = 0; place < p.count; ++place)
        {
            const double off = std::min (4.0, std::abs (energies[t] - targets[place]));
            p.places[t * p.count + place] = (float) (0.25 * off * off + (isRequested ? 0.2 * (double) place : 0.0));
        }
    }

    return p;
}
}

Result<plan::SetPlan> Autopilot::arrange (const std::vector<TrackId>& ids, const Wish& wish, const std::function<bool (double)>& keepGoing) const
{
    std::vector<TrackRef> tracks;
    std::unordered_set<TrackId> seen;
    for (const auto id : ids)
        if (const auto track = sources.tracks.find (id); track != nullptr && isPlayable (*track) && seen.insert (id).second) tracks.push_back (track);

    if (tracks.empty()) return Error { ids.empty() ? "there are no tracks to arrange" : "none of these tracks has been analyzed yet, or their files are missing" };
    if (tracks.size() > most) return Error { "a set can have " + std::to_string (most) + " tracks at most, and these are " + std::to_string (tracks.size()) };

    // The search takes seconds, the mixes some milliseconds each.
    constexpr double searching = 0.6;
    const auto order = findOrder (problemOf (tracks, wish), wish.seed, keepGoing == nullptr ? keepGoing : [&] (double done) { return keepGoing (done * searching); });
    const auto canceled = Error { "canceled" };
    if (order.empty()) return canceled;

    plan::SetPlan plan;
    std::vector<std::string> styles;

    for (std::size_t i = 0; i < order.size(); ++i)
    {
        const auto& track = *tracks[(std::size_t) order[i]];
        if (i == 0)
        {
            append (plan, openWith (plan, track));
            continue;
        }

        const auto& last = plan.items.back();
        const auto& before = *tracks[(std::size_t) order[i - 1]];
        const auto fit = weighInSet (sideAs (before, last.tempoRatio, last.semitones), sideAs (track));
        const auto leaving = whenToLeave (plan, last, before, wish, 0);
        if (! leaving) return Error { "i" + std::to_string (last.id) + " has no place to leave" };

        auto found = Handover (sources, suggester, styles).find (plan, track, fit, *leaving);
        if (! found) return found.error();
        found->step.item.why = found->step.mix.why = found->step.why.empty() ? fit.reason() : fit.reason() + "; " + found->step.why;
        styles.push_back (found->step.mix.style);
        append (plan, std::move (found->step));

        if (keepGoing != nullptr && ! keepGoing (searching + (1 - searching) * (double) i / (double) order.size())) return canceled;
    }

    return plan;
}
}
