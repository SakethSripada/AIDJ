#include "autopilot/Autopilot.h"
#include "autopilot/Choice.h"
#include "autopilot/Handover.h"
#include "autopilot/Pairing.h"
#include "autopilot/Stay.h"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace spritz::autopilot
{
namespace
{
using Clock = std::chrono::steady_clock;

constexpr std::size_t considered = 4;               // tracks that a mix is looked for
constexpr int listenedTo = 4;                       // mixes per track, with time

std::string sentence (std::vector<std::string> parts)
{
    std::string text;
    for (auto& p : parts) if (! p.empty()) text += (text.empty() ? "" : "; ") + p;
    return text;
}

/** With the time filled in, so that it is only asked for once. */
Wish timed (Wish wish)
{
    if (wish.now == 0) wish.now = std::chrono::duration_cast<std::chrono::seconds> (std::chrono::system_clock::now().time_since_epoch()).count();
    return wish;
}
}

Autopilot::Autopilot (const library::Library& l, critic::Sources s) : Autopilot (l, std::move (s), critic::suggest) {}

Autopilot::Autopilot (const library::Library& l, critic::Sources s, Suggester suggest)
    : library (l), sources (std::move (s)), suggester (std::move (suggest))
{
}

Result<Step> Autopilot::next (const plan::SetPlan& plan, const Wish& asked, double earliestBar, double seconds) const
{
    const auto until = Clock::now() + std::chrono::duration_cast<Clock::duration> (std::chrono::duration<double> (std::clamp (seconds, 0.0, 3600.0)));
    const auto wish = timed (asked);
    const auto offer = offerOf (library, sources.tracks, wish);
    if (offer.tracks.empty() && offer.requested.empty())
        return Error { "there is no track to play: " + std::string (library.size() == 0 ? "the library is empty" : "none has been analyzed yet, or their files are missing") };

    const Heard heard (plan, library, sources.tracks, wish.now);

    if (plan.items.empty())
    {
        const auto first = choose (offer, heard, nullptr, nullptr, wish, 1);
        auto step = openWith (plan, *first.front().track);
        step.item.why = step.why = sentence ({ first.front().why, step.why });
        keepShort (plan, step.item, *first.front().track, wish);
        return step;
    }

    const auto& last = plan.items.back();
    const auto lastTrack = sources.tracks.find (last.track);
    if (lastTrack == nullptr || lastTrack->analysis == nullptr || ! lastTrack->analysis->grid.isValid())
        return Error { "i" + std::to_string (last.id) + " plays t" + std::to_string (last.track) + ", which " + (lastTrack == nullptr ? "isn't in the library" : "hasn't been analyzed") + ", so nothing can be mixed out of it" };

    const auto leaving = whenToLeave (plan, last, *lastTrack, wish, earliestBar);
    if (! leaving) return Error { "i" + std::to_string (last.id) + " is over before anything may begin; extend it first" };

    const auto candidates = choose (offer, heard, &last, lastTrack.get(), wish, considered);
    const Handover handover (sources, suggester, heard.styles());
    const auto valueOf = [] (const Candidate& c, const Handover::Found& f) { return c.worth * (0.35 + 0.65 * std::clamp (f.score / 100, 0.0, 1.0)); };

    struct Option { const Candidate* track; Handover::Found found; };
    std::optional<Option> best;
    std::string problem;

    // First by rules, which always gives an answer.
    std::vector<std::pair<double, const Candidate*>> order;
    for (auto& c : candidates)
    {
        auto found = handover.find (plan, *c.track, c.fit, *leaving);
        if (! found) { problem = found.error().message; continue; }
        order.push_back ({ valueOf (c, *found), &c });
        if (! best || valueOf (c, *found) > valueOf (*best->track, best->found)) best = Option { &c, std::move (*found) };
    }

    if (! best) return Error { problem };

    // Then by listening, to the most promising first, for as long as there is time.
    std::stable_sort (order.begin(), order.end(), [] (auto& a, auto& b) { return a.first > b.first; });
    const auto keepGoing = [until] (double) { return Clock::now() < until; };
    std::optional<Option> listened;

    for (auto& [value, c] : order)
    {
        if (seconds <= 0 || ! keepGoing (0)) break;
        auto found = handover.find (plan, *c->track, c->fit, *leaving, listenedTo, keepGoing);
        if (! keepGoing (0)) break;                         // what was cut short says nothing
        if (! found) continue;
        if (! listened || valueOf (*c, *found) > valueOf (*listened->track, listened->found)) listened = Option { c, std::move (*found) };
    }

    if (listened) best = std::move (listened);

    auto step = std::move (best->found.step);
    step.why = sentence ({ best->track->why, best->track->fit.reason(), step.why });
    step.item.why = step.mix.why = step.why;

    auto planned = plan;
    append (planned, step);
    keepShort (planned, step.item, *best->track->track, wish);
    return step;
}
}
