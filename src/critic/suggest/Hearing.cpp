#include "critic/suggest/Hearing.h"
#include "plan/Styles.h"
#include <algorithm>
#include <atomic>
#include <exception>
#include <map>
#include <mutex>
#include <thread>

namespace spritz::critic
{
namespace
{
constexpr double barsAround = 4;                // enough to compare with, and half the work of 8

/** Asks for each sound once, and never for two at the same time. */
class SharedSounds
{
public:
    explicit SharedSounds (const Sources& s) : sources (s) {}

    AssetRef find (TrackId id)
    {
        const std::lock_guard guard (lock);
        const auto known = sounds.find (id);
        return known != sounds.end() ? known->second : sounds[id] = sources.asset (id);
    }

private:
    const Sources& sources;
    std::mutex lock;
    std::map<TrackId, AssetRef> sounds;
};

/** The progress of several renders as one. */
class Progress
{
public:
    Progress (std::size_t count, const std::function<bool (double)>& k) : parts (count), keepGoing (k) {}

    bool report (std::size_t index, double part)
    {
        const std::lock_guard guard (lock);
        parts[index] = part;
        double sum = 0;
        for (const double p : parts) sum += p;
        if (! isCanceled && keepGoing) isCanceled = ! keepGoing (sum / (double) parts.size());
        return ! isCanceled;
    }

    bool wasCanceled()
    {
        const std::lock_guard guard (lock);
        return isCanceled;
    }

private:
    std::mutex lock;
    std::vector<double> parts;
    const std::function<bool (double)>& keepGoing;
    bool isCanceled = false;
};
}

Hearing::Hearing (plan::SetPlan p, int f, TrackId t, const Sources& s)
    : plan (std::move (p)), from (f), next (plan.nextId), mix (0), to (t), sources (s)
{
    for (const auto& i : plan.items) next = std::max (next, i.id + 1);
    for (const auto& m : plan.mixes) next = std::max (next, m.id + 1);
    for (const auto& l : plan.layers) next = std::max (next, l.id + 1);
    for (const auto& h : plan.hits) next = std::max (next, h.id + 1);
    for (const auto& g : plan.gestures) next = std::max (next, g.id + 1);
    mix = next + 1;
}

plan::SetPlan Hearing::planWith (const Suggested& s) const
{
    auto result = plan;
    plan::Item item;
    item.id = next;
    item.track = to;
    item.tempoRatio = s.tempoRatio;
    item.semitones = s.semitones;
    result.items.push_back (std::move (item));

    auto way = s.mix;
    way.id = mix;
    way.from = from;
    way.to = next;
    result.mixes.push_back (std::move (way));
    result.nextId = mix + 1;
    return result;
}

bool Hearing::complete (Suggested& s) const
{
    auto whole = planWith (s);
    if (! plan::applyStyle (whole.mixes.back(), whole, sources.tracks)) return false;
    if (! plan::compile (whole, sources.tracks, {})) return false;
    s.mix.outLanes = std::move (whole.mixes.back().outLanes);
    s.mix.inLanes = std::move (whole.mixes.back().inLanes);
    return true;
}

Status Hearing::listen (const std::vector<Suggested*>& all, const std::function<bool (double)>& keepGoing) const
{
    SharedSounds sounds (sources);
    const Sources shared { sources.tracks, [&] (TrackId id) { return sounds.find (id); }, sources.sample };
    Progress progress (all.size(), keepGoing);
    std::vector<std::string> problems (all.size());
    std::atomic<std::size_t> nextOne { 0 };

    const auto work = [&]
    {
        for (auto i = nextOne++; i < all.size() && ! progress.wasCanceled(); i = nextOne++)
        {
            // An exception that leaves a thread would end the program.
            try
            {
                AuditionRequest request;
                request.plan = planWith (*all[i]);
                request.spot = mix;
                request.barsAround = barsAround;
                auto heard = audition (request, shared, [&] (double part) { return progress.report (i, part); });
                if (heard) all[i]->report = std::move (heard->report);
                else       problems[i] = heard.error().message;
            }
            catch (const std::exception& e) { problems[i] = e.what(); }
        }
    };

    // One core stays free for whatever is playing meanwhile.
    const auto cores = (std::size_t) std::max (2u, std::thread::hardware_concurrency()) - 1;
    std::vector<std::thread> helpers;
    for (std::size_t i = 1; i < std::min (cores, all.size()); ++i) helpers.emplace_back (work);
    work();
    for (auto& h : helpers) h.join();

    if (progress.wasCanceled()) return Error { "canceled" };
    for (const auto& p : problems) if (! p.empty()) return Error { p };
    return Ok {};
}
}
