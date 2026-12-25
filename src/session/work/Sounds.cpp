#include "Sounds.h"
#include <algorithm>
#include <chrono>
#include <condition_variable>

namespace spritz::session
{
namespace
{
std::int64_t bytesOf (Frame frames, int stems)      { return frames * stems * 2 * (std::int64_t) sizeof (std::int16_t); }

/** So many are loaded whatever they weigh: what plays, and what comes next. */
constexpr std::size_t indispensable = 2;
}

Sounds::Sounds (Setup s, Workers& w) : setup (std::move (s)), workers (w) {}

AssetRef Sounds::find (TrackId id) const
{
    const std::lock_guard lock (mutex);
    const auto found = entries.find (id);
    if (found == entries.end()) return nullptr;
    found->second.usedAt = ++uses;
    return found->second.asset;
}

std::optional<std::string> Sounds::problem (TrackId id) const
{
    const std::lock_guard lock (mutex);
    const auto found = entries.find (id);
    return found == entries.end() || found->second.problem.empty() ? std::nullopt : std::optional (found->second.problem);
}

double Sounds::expectedSeconds() const      { const std::lock_guard lock (mutex); return 1.5 * usualSeconds; }

std::int64_t Sounds::bytes() const
{
    const std::lock_guard lock (mutex);
    std::int64_t sum = 0;
    for (auto& [id, e] : entries) sum += e.bytes;
    return sum;
}

void Sounds::begin (TrackId id, Entry& entry)
{
    if (entry.isLoading) return;
    entry.isLoading = true;
    entry.problem.clear();
    workers.post ([this, id] { run (id); });
}

void Sounds::run (TrackId id)
{
    using Clock = std::chrono::steady_clock;
    const auto began = Clock::now();
    const auto track = setup.tracks.find (id);
    auto loaded = track != nullptr ? setup.load (*track) : Result<AssetRef> (Error { "it is no longer in the library" });
    if (loaded && *loaded == nullptr) loaded = Error { "it has no sound" };

    std::vector<Done> waiting;
    {
        const std::lock_guard lock (mutex);
        auto& entry = entries[id];
        entry.isLoading = false;
        entry.usedAt = ++uses;
        waiting.swap (entry.waiting);

        if (loaded)
        {
            entry.asset = *loaded;
            entry.bytes = bytesOf (entry.asset->frames(), entry.asset->stems());
            usualSeconds += 0.3 * (std::chrono::duration<double> (Clock::now() - began).count() - usualSeconds);
        }
        else entry.problem = loaded.error().message;

        if (entry.mustRenew)
        {
            entry.mustRenew = false;
            begin (id, entry);
        }

        trim();
    }

    for (auto& done : waiting) done (loaded);
    if (setup.changed) setup.changed (id);
}

void Sounds::load (TrackId id, Done done)
{
    AssetRef there;
    {
        const std::lock_guard lock (mutex);
        auto& entry = entries[id];
        entry.usedAt = ++uses;
        there = entry.asset;

        if (there == nullptr)
        {
            entry.waiting.push_back (std::move (done));
            begin (id, entry);
            return;
        }
    }
    done (there);
}

Result<AssetRef> Sounds::load (TrackId id)
{
    struct Waiting
    {
        std::mutex mutex;
        std::condition_variable isDone;
        std::optional<Result<AssetRef>> result;
    };

    const auto w = std::make_shared<Waiting>();
    load (id, [w] (Result<AssetRef> r)
    {
        { const std::lock_guard lock (w->mutex); w->result = std::move (r); }
        w->isDone.notify_all();
    });

    std::unique_lock lock (w->mutex);
    while (! w->result)
    {
        // Without threads, this one has to do it.
        lock.unlock();
        const bool didSomething = workers.runOne();
        lock.lock();
        if (! w->result && ! didSomething) w->isDone.wait_for (lock, std::chrono::milliseconds (50));
    }
    return *w->result;
}

void Sounds::want (const std::vector<TrackId>& inOrder, const std::vector<TrackId>& alsoUsed)
{
    std::vector<TrackId> plan;
    for (const auto id : inOrder)
        if (std::find (plan.begin(), plan.end(), id) == plan.end()) plan.push_back (id);

    const std::lock_guard lock (mutex);
    needed.clear();
    std::int64_t sum = 0;

    for (const auto id : plan)
    {
        const auto found = entries.find (id);
        const bool isThere = found != entries.end() && found->second.asset != nullptr;
        sum += isThere ? found->second.bytes : expectedBytes (id);
        if (needed.size() >= indispensable && sum > setup.budget) break;
        needed.push_back (id);
    }

    for (const auto id : needed)
    {
        auto& entry = entries[id];
        if (entry.asset == nullptr && entry.problem.empty()) begin (id, entry);
    }

    needed.insert (needed.end(), alsoUsed.begin(), alsoUsed.end());
    trim();
}

void Sounds::renew (TrackId id)
{
    const std::lock_guard lock (mutex);
    const auto found = entries.find (id);
    if (found == entries.end()) return;

    auto& entry = found->second;
    entry.problem.clear();
    if (entry.isLoading)                entry.mustRenew = true;
    else if (entry.asset != nullptr)    begin (id, entry);
}

std::int64_t Sounds::expectedBytes (TrackId id) const
{
    const auto track = setup.tracks.find (id);
    if (track == nullptr) return 0;
    return bytesOf ((Frame) (track->seconds * setup.sampleRate), track->hasStems ? numStems : 1);
}

void Sounds::trim()
{
    std::int64_t sum = 0;
    for (auto& [id, e] : entries) sum += e.bytes;

    while (sum > setup.budget)
    {
        auto oldest = entries.end();
        for (auto e = entries.begin(); e != entries.end(); ++e)
        {
            const bool isNeeded = std::find (needed.begin(), needed.end(), e->first) != needed.end();
            if (isNeeded || e->second.asset == nullptr || e->second.isLoading) continue;
            if (oldest == entries.end() || e->second.usedAt < oldest->second.usedAt) oldest = e;
        }

        if (oldest == entries.end()) return;
        sum -= oldest->second.bytes;
        entries.erase (oldest);
    }
}
}
