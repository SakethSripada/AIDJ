#include "MixPlaces.h"
#include "plan/Styles.h"
#include <algorithm>
#include <cmath>

namespace spritz::control
{
double barsOf (const Track& track)
{
    if (track.analysis != nullptr && track.analysis->bars > 0) return track.analysis->bars;
    return std::floor (track.seconds * track.fileBpm / 240);
}

double endBarOf (const plan::Item& item, const Track& track)
{
    const auto bars = barsOf (track);
    return item.outBar > 0 ? (bars > 0 ? std::min (item.outBar, bars) : item.outBar) : bars;
}

std::optional<double> phraseFrom (const Track& track, double bar)
{
    if (track.analysis != nullptr && ! track.analysis->phrases.empty())
    {
        for (const int phrase : track.analysis->phrases)
            if (phrase >= bar - 1.0e-6) return phrase;
        return {};
    }

    const auto next = std::ceil (bar / 8 - 1.0e-6) * 8;
    return next < barsOf (track) ? std::optional (next) : std::nullopt;
}

double mixOutBar (const plan::Item& item, const Track& track, double bars, double notBefore)
{
    const auto latest = std::max (notBefore, endBarOf (item, track) - bars);
    const auto* analysis = track.analysis.get();

    // The outro is where the producer left room for the next track.
    if (analysis != nullptr)
        for (const auto& section : analysis->sections)
            if (section.kind == Section::Kind::outro && section.bar >= notBefore && section.bar <= latest)
                return section.bar;

    double best = -1;
    for (auto phrase = phraseFrom (track, notBefore); phrase && *phrase <= latest; phrase = phraseFrom (track, *phrase + 1))
        best = *phrase;
    return best >= 0 ? best : latest;
}

double startForPhrase (const Track& track, double bar, double ahead, double earliest, double latest)
{
    if (track.analysis == nullptr) return bar;
    constexpr double farthest = 8;
    double best = bar, distance = farthest + 0.5;

    for (const int phrase : track.analysis->phrases)
        if (const auto start = phrase - ahead; start >= earliest && start <= latest && std::abs (start - bar) < distance)
        {
            best = start;
            distance = std::abs (start - bar);
        }
    return best;
}

plan::Mix makeMix (const plan::SetPlan& plan, const plan::Item& from, const plan::Item& to, const TrackSource& tracks)
{
    const auto a = tracks.find (from.track), b = tracks.find (to.track);
    const auto* style = plan::findStyle ("bass swap");

    plan::Mix mix;
    mix.from = from.id;
    mix.to = to.id;
    mix.style = style != nullptr ? std::string (style->name) : "";
    mix.bars = style != nullptr ? style->usualBars : 16;
    mix.inBar = to.inBar;

    // An item plays at least its first phrases before the next mix begins.
    const auto* into = plan.mixInto (from.id);
    const auto begun = from.inBar + (into != nullptr ? into->bars : 0);
    if (a != nullptr)
    {
        if (const auto room = endBarOf (from, *a) - begun; room > 0 && mix.bars > room) mix.bars = std::max (1.0, std::floor (room));
        mix.atBar = mixOutBar (from, *a, mix.bars, begun);
    }

    if (b != nullptr && barsOf (*b) > 0) mix.bars = std::min (mix.bars, std::max (1.0, barsOf (*b) - to.inBar));
    mix.switchBar = std::round (mix.bars * (style != nullptr ? style->switchAt : 0.5));
    return mix;
}
}
