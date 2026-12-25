#include "autopilot/Choice.h"
#include "autopilot/Energy.h"
#include "autopilot/Pairing.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include <optional>

/** Rank decides before worth: what nobody has heard yet comes first, then the same artist again, then what was
    heard long ago, and the track that is playing only if there is no other. A bad fit costs a short transition,
    a repeated track costs the evening. */
namespace spritz::autopilot
{
namespace
{
enum Rank { fresh, sameArtist, longAgo, notLongAgo, again };

constexpr double fits = 1.0;                        // distanceOf()
constexpr std::int64_t week = 7 * 24 * 3600;

/** 0 to 1, the same for the same question. */
double scatter (std::uint32_t seed, TrackId track, int place)
{
    auto x = (std::uint64_t) track * 0x9e3779b97f4a7c15ull ^ (std::uint64_t) seed << 32 ^ (std::uint64_t) place;
    x = (x ^ x >> 31) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ x >> 27) * 0x94d049bb133111ebull;
    return (double) (x >> 40) * 0x1p-24;
}

double closeness (double energy, double target)
{
    const double off = (energy - target) / 1.5;
    return 0.2 + 0.8 * std::exp (-0.5 * off * off);
}

double liking (const Track& t, std::int64_t now)
{
    constexpr double stars[] { 1.0, 0.8, 0.9, 1.0, 1.05, 1.1 };
    const double rated = stars[std::clamp (t.rating, 0, 5)];
    const bool isWorn = t.lastPlayedAt > 0 && now >= t.lastPlayedAt && now - t.lastPlayedAt < week;
    return isWorn ? rated * 0.92 : rated;
}

class Judge
{
public:
    Judge (const Offer& o, const Heard& h, const plan::Item* i, const Track* t, const Wish& w)
        : offer (o), heard (h), wish (w)
    {
        if (t != nullptr && i != nullptr) current.emplace (sideAs (*t, i->tempoRatio, i->semitones));

        target = wish.energy.empty() ? (heard.count() > 0 ? waveAfter (heard.energies(), wish.seed) : opening()) : wish.energy.front();
        // Nobody jumps from a ballad to the peak, whatever is asked for. It takes two or three tracks.
        if (t != nullptr) target = std::clamp (target, t->analysis->energy - 2.0, t->analysis->energy + 2.0);
    }

    Candidate judge (const TrackRef& track) const
    {
        Candidate c { track, {}, fresh, 0, {} };
        if (current) c.fit = weighInSet (*current, sideAs (*track));

        const int ago = heard.track (track->id), artistAgo = heard.artist (*track);
        const auto many = (double) offer.tracks.size();
        if (ago == 1)               c.rank = again;
        else if (ago > 0)           c.rank = ago >= many * 0.6 ? longAgo : notLongAgo;
        else if (artistAgo == 1)    c.rank = sameArtist;

        c.worth = harmonyOf (c.fit) * closeness (track->analysis->energy, target) * liking (*track, wish.now);
        c.worth *= 0.95 + 0.1 * scatter (wish.seed, track->id, heard.count());

        if (ago > 0)                                    c.worth *= std::min (1.0, ago / many);
        else if (const int s = heard.song (*track))     c.worth *= s < 20 ? 0.2 : 0.6;
        if (artistAgo > 0)                              c.worth *= artistAgo == 1 ? 0.3 : artistAgo == 2 ? 0.6 : artistAgo < 6 ? 0.85 : 1.0;
        return c;
    }

private:
    /** A set opens a little below the middle of what there is, so that there is somewhere to go. */
    double opening() const
    {
        std::vector<float> all;
        for (auto& t : offer.tracks) all.push_back (t->analysis->energy);
        if (all.empty()) return 5;
        const auto place = all.begin() + (std::ptrdiff_t) (all.size() * 3 / 10);
        std::nth_element (all.begin(), place, all.end());
        return *place;
    }

    const Offer& offer;
    const Heard& heard;
    const Wish& wish;
    std::optional<library::Side> current;
    double target = 5;
};

/** Ahead by one more: a track that nothing goes with leads into a corner. */
double prospects (const Track& track, const Offer& offer, const Heard& heard)
{
    constexpr std::size_t looks = 300;
    const auto from = sideAs (track);
    const auto stride = std::max<std::size_t> (1, offer.tracks.size() / looks);
    double best = 0;

    for (std::size_t i = 0; i < offer.tracks.size(); i += stride)
    {
        const auto& t = *offer.tracks[i];
        if (t.id != track.id && heard.track (t.id) == 0) best = std::max (best, harmonyOf (weighInSet (from, sideAs (t))));
    }

    return best;
}

bool isBetter (const Candidate& a, const Candidate& b)
{
    if (a.rank != b.rank) return a.rank < b.rank;
    if (a.worth != b.worth) return a.worth > b.worth;
    return a.track->id < b.track->id;
}

/** Puts what was asked for in front: itself if it fits, else tracks that lead there. Each of those has to
    shorten the way by a good part, so it takes a few at most. */
void serveWishes (std::vector<Candidate>& all, const Offer& offer, const Judge& judge, const Heard& heard)
{
    std::vector<Candidate> wanted;
    for (auto& t : offer.requested)
        if (heard.track (t->id) == 0) wanted.push_back (judge.judge (t));
    if (wanted.empty()) return;

    const auto nearest = std::min_element (wanted.begin(), wanted.end(), [] (auto& a, auto& b) { return distanceOf (a.fit) < distanceOf (b.fit); });
    const double way = distanceOf (nearest->fit);
    const auto isWanted = [&] (const Candidate& c) { return std::any_of (wanted.begin(), wanted.end(), [&] (auto& w) { return w.track->id == c.track->id; }); };

    if (way > fits)
    {
        const auto goal = sideAs (*nearest->track);
        bool canLead = false;

        for (auto& c : all)
        {
            if (c.rank > sameArtist || isWanted (c)) continue;
            const auto onward = weighInSet (sideAs (*c.track, c.fit.octave), goal);
            const double here = distanceOf (c.fit), there = distanceOf (onward);
            if (there > way * 0.6 || here > way * 0.8) continue;
            c.rank = -1;
            c.worth *= std::exp (-0.5 * (here * here + there * there)) / harmonyOf (c.fit);      // two short steps, not a long one and a tiny one
            c.why = "leads to " + (nearest->track->title.empty() ? "t" + std::to_string (nearest->track->id) : nearest->track->title) + ", which was asked for";
            canLead = true;
        }

        if (canLead) return;
    }

    // Several that fit are taken in the order that suits; if none does, the nearest one goes in with a short mix.
    std::erase_if (all, isWanted);
    for (auto& w : wanted)
    {
        const double distance = distanceOf (w.fit);
        if (distance > std::max (fits, way)) w.rank = sameArtist;
        else { w.rank = -1; w.why = "asked for"; }
        all.push_back (std::move (w));
    }
}
}

Offer offerOf (const library::Library& library, const TrackSource& source, const Wish& wish)
{
    Offer offer;
    const auto add = [] (std::vector<TrackRef>& list, const TrackRef& track) { if (track != nullptr && isPlayable (*track)) list.push_back (track); };

    if (wish.pool.empty())
        for (auto& m : library.search ({ {}, {}, {}, library::SortBy::position, false, 0, 0 }).items) add (offer.tracks, m.track);
    else
        for (const auto id : wish.pool) add (offer.tracks, source.find (id));

    for (const auto id : wish.requested) add (offer.requested, source.find (id));
    return offer;
}

std::vector<Candidate> choose (const Offer& offer, const Heard& heard, const plan::Item* last, const Track* lastTrack, const Wish& wish, std::size_t count)
{
    const Judge judge (offer, heard, last, lastTrack, wish);
    std::vector<Candidate> all;
    all.reserve (offer.tracks.size() + offer.requested.size());
    for (auto& t : offer.tracks) all.push_back (judge.judge (t));
    serveWishes (all, offer, judge, heard);

    const auto looked = std::min (all.size(), count * 3);
    std::partial_sort (all.begin(), all.begin() + (std::ptrdiff_t) looked, all.end(), isBetter);
    all.resize (looked);

    for (auto& c : all) c.worth *= 0.6 + 0.4 * prospects (*c.track, offer, heard);
    std::sort (all.begin(), all.end(), isBetter);
    if (all.size() > count) all.resize (count);

    // Below the first rank there is nothing to compare with.
    std::erase_if (all, [rank = all.empty() ? 0 : all.front().rank] (auto& c) { return c.rank != rank; });
    return all;
}
}
