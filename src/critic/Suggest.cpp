#include "critic/Suggest.h"
#include "critic/suggest/Hearing.h"
#include "critic/suggest/Rules.h"
#include <iterator>
#include <algorithm>
#include <cmath>

namespace spritz::critic
{
namespace
{
constexpr float certainKey = 0.35f;
constexpr double acceptable = 40;              // points; nobody wants to hear what has fewer

Result<TrackRef> trackFor (TrackId id, const TrackSource& tracks)
{
    auto track = tracks.find (id);
    const auto name = "t" + std::to_string (id);
    if (track == nullptr) return Error { name + " isn't in the library" };
    if (track->analysis == nullptr || ! track->analysis->grid.isValid()) return Error { name + " hasn't been analyzed yet; analyze it first" };
    return track;
}

/** The plan up to the item that is left. */
plan::SetPlan upTo (const plan::SetPlan& plan, int from)
{
    auto result = plan;
    const auto last = std::find_if (result.items.begin(), result.items.end(), [from] (auto& i) { return i.id == from; });
    result.items.erase (last + 1, result.items.end());
    std::erase_if (result.mixes, [&] (auto& m) { return result.item (m.from) == nullptr || result.item (m.to) == nullptr; });
    std::erase_if (result.layers, [&] (auto& l) { return result.item (l.over) == nullptr; });
    std::erase_if (result.hits, [&] (auto& h) { return result.item (h.over) == nullptr; });
    std::erase_if (result.gestures, [&] (auto& g) { return result.item (g.over) == nullptr; });
    return result;
}

/** The ways of playing the new track that bring it closest: counted as it is, half or double, and in another
    key if that is what it takes. */
std::vector<Pairing> pairingsFor (const SuggestRequest& request, const Track& from, const Track& to)
{
    const auto& item = *request.plan.item (request.from);
    Pairing pair { Shape (from), Shape (to), item };

    if (const auto* mix = request.plan.mixInto (item.id)) pair.entered = mix->inBar + mix->switchBar / item.tempoRatio;
    else                                                  pair.entered = item.inBar;
    for (const auto* mix = request.plan.mixInto (item.id); mix != nullptr; mix = request.plan.mixInto (mix->from)) pair.recentStyles.push_back (mix->style);

    const double plain = to.analysis->grid.bpm() / pair.bpm();
    for (const double ratio : { 1.0, 0.5, 2.0 })
        if (ratio == 1 || std::abs (std::log (plain * ratio)) < std::abs (std::log (plain * pair.tempoRatio)) - 0.05) pair.tempoRatio = ratio;
    pair.stretch = plain * pair.tempoRatio - 1;

    const auto &a = *from.analysis, &b = *to.analysis;
    pair.knowsKeys = a.key && b.key && std::min (a.keyConfidence, b.keyConfidence) >= certainKey;
    std::vector<Pairing> result { pair };
    if (! pair.knowsKeys) return result;

    const auto old = a.key->transposed (item.semitones);
    result.front().keysFit = isCompatible (old, *b.key);
    if (result.front().keysFit) return result;

    if (const auto shift = shiftToMatch (*b.key, old, 1))
    {
        pair.semitones = *shift;
        result.push_back (pair);
    }
    return result;
}

struct Rated { const Pairing* pairing; Candidate way; };

/** 1 for the same thing twice, 0 if nothing is the same. */
double likeness (const Rated& a, const Rated& b)
{
    return (a.way.style == b.way.style ? 0.5 : 0.0) + (std::abs (a.way.leave - b.way.leave) < 8 ? 0.25 : 0.0) + (std::abs (a.way.enter - b.way.enter) < 8 ? 0.25 : 0.0);
}

/** The best ones, each of them different enough from those before it. */
template <class Thing, class Look, class Score>
std::vector<Thing> chooseDifferent (const std::vector<Thing>& all, std::size_t count, const Look& look, const Score& score)
{
    constexpr double costOfLikeness = 14, tooAlike = 0.8;
    std::vector<Thing> chosen;

    while (chosen.size() < count)
    {
        const Thing* best = nullptr;
        double most = 0;
        for (const auto& thing : all)
        {
            double alike = 0;
            for (const auto& c : chosen) alike = std::max (alike, likeness (look (c), look (thing)));
            const double worth = score (thing) - costOfLikeness * alike;
            if (alike < tooAlike && (best == nullptr || worth > most)) { best = &thing; most = worth; }
        }
        if (best == nullptr) break;
        chosen.push_back (*best);
    }
    return chosen;
}

/** Exits that work between any two tracks, in case everything else turns out to be bad. */
bool isSafe (const Rated& r)                    { return r.way.style->name == "echo out" || r.way.style->name == "cut"; }

std::string sentence (const Candidate& way, const Report& report)
{
    std::string text;
    for (std::size_t i = 0; i < way.reasons.size() && i < 3; ++i) text += (i > 0 ? ", " : "") + way.reasons[i];
    if (text.empty()) text = "nothing gets in the way";

    const auto problem = std::find_if (report.findings.begin(), report.findings.end(), [] (auto& f) { return f.level != Finding::Level::fine && ! f.isIntended; });
    return problem != report.findings.end() ? text + "; but " + problem->text : text;
}
}

Result<std::vector<Suggested>> suggest (const SuggestRequest& request, const Sources& sources, const std::function<bool (double)>& keepGoing)
{
    const auto* item = request.plan.item (request.from);
    if (item == nullptr) return Error { "there is no i" + std::to_string (request.from) + " in the plan" };
    const auto from = trackFor (item->track, sources.tracks), to = trackFor (request.to, sources.tracks);
    if (! from) return from.error();
    if (! to) return to.error();

    std::string style;
    if (! request.style.empty())
    {
        const auto* found = plan::findStyle (request.style);
        if (found == nullptr) return Error { "there is no style '" + request.style + "'" };
        style = found->name;
    }

    // The mix that brings the old track has to be over before the next one begins.
    double earliest = std::max (request.earliestBar, item->inBar);
    if (const auto* mix = request.plan.mixInto (item->id)) earliest = std::max (earliest, mix->inBar + mix->bars / item->tempoRatio);

    const auto pairings = pairingsFor (request, **from, **to);
    std::vector<Rated> all;
    for (const auto& pairing : pairings)
        for (auto& way : candidatesFor (pairing, style, earliest, request.latestBar))
            if (rate (way, pairing)) all.push_back ({ &pairing, std::move (way) });

    const auto itself = [] (const Rated& r) -> const Rated& { return r; };
    const auto byRules = [] (const Rated& r) { return r.way.score; };
    const auto wanted = (std::size_t) std::clamp (request.count, 1, 20);

    // Tried one after the other until enough of them can be written; a style may refuse a place.
    Hearing hearing (upTo (request.plan, request.from), request.from, request.to, sources);
    const auto complete = [&] (const Rated& r) -> std::optional<Suggested>
    {
        Suggested s;
        s.tempoRatio = r.pairing->tempoRatio;
        s.semitones = r.pairing->semitones;
        s.score = r.way.score;
        s.mix.atBar = r.way.atBar (*r.pairing);
        s.mix.inBar = r.way.inBar (*r.pairing);
        s.mix.bars = r.way.bars;
        s.mix.switchBar = r.way.change;
        s.mix.style = r.way.style->name;
        s.reason = sentence (r.way, {});
        if (! hearing.complete (s)) return {};
        return s;
    };

    struct Tried { Rated rated; Suggested suggested; };
    std::vector<Tried> tried;
    const auto take = [&] (const std::vector<Rated>& chosen)
    {
        for (const auto& r : chosen)
            if (auto s = complete (r)) tried.push_back ({ r, std::move (*s) });
    };

    const auto renders = (std::size_t) std::clamp (request.renders, 0, 50);
    auto chosen = chooseDifferent (all, renders > 0 ? renders : wanted, itself, byRules);

    if (renders > 2 && style.empty() && std::none_of (chosen.begin(), chosen.end(), isSafe))
    {
        std::vector<Rated> safe;
        std::copy_if (all.begin(), all.end(), std::back_inserter (safe), isSafe);
        const auto best = std::max_element (safe.begin(), safe.end(), [] (auto& a, auto& b) { return a.way.score < b.way.score; });
        if (best != safe.end()) chosen.back() = *best;
    }
    take (chosen);

    if (renders > 0)
    {
        std::vector<Suggested*> list;
        for (auto& t : tried) list.push_back (&t.suggested);
        if (const auto s = hearing.listen (list, keepGoing); ! s) return s.error();

        for (auto& t : tried)
        {
            auto& s = t.suggested;
            s.score = 0.5 * t.rated.way.score + 0.5 * s.report.score - (s.report.hasFault() ? 20 : 0);
            s.reason = sentence (t.rated.way, s.report);
        }

        // Something broken is only offered if there is nothing else.
        const auto isBroken = [] (const Tried& t) { return t.suggested.report.hasFault(); };
        if (! std::all_of (tried.begin(), tried.end(), isBroken)) std::erase_if (tried, isBroken);
    }

    std::erase_if (tried, [] (auto& t) { return t.suggested.score < acceptable; });

    std::vector<Suggested> result;
    for (auto& t : chooseDifferent (tried, wanted, [] (const Tried& x) -> const Rated& { return x.rated; }, [] (const Tried& x) { return x.suggested.score; }))
        result.push_back (std::move (t.suggested));
    std::stable_sort (result.begin(), result.end(), [] (auto& a, auto& b) { return a.score > b.score; });
    return result;
}
}
