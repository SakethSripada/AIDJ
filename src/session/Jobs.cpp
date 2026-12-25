#include "SessionImpl.h"
#include "control/script/Values.h"
#include <algorithm>
#include <chrono>
#include <cmath>

/** Slow work beside the music: visible, cancelable, and giving way to the audio thread. */
namespace spritz::session
{
using control::refOf;

namespace
{
constexpr std::size_t shown = 50;                           // jobs that are done, for whoever looks later
constexpr float busy = 0.6f;                                // load of the audio thread
}

int Session::Impl::startJob (std::string what, Work work)
{
    const Change change (*this);
    const int id = ++lastJob;
    const auto control = controls[id] = std::make_shared<JobControl>();
    Job job;
    job.id = id;
    job.what = std::move (what);
    now.jobs.push_back (std::move (job));
    touch();

    workers.post ([this, id, control, work = std::move (work)]
    {
        auto status = control->isCanceled ? Status (Error { "canceled" }) : work (*control);
        later ([this, id, status = std::move (status)] { endJob (id, status); });
    });
    return id;
}

int Session::Impl::failedJob (std::string what, std::string problem)
{
    const Change change (*this);
    Job job;
    job.id = ++lastJob;
    job.what = std::move (what);
    now.jobs.push_back (std::move (job));
    controls[lastJob] = std::make_shared<JobControl>();
    endJob (lastJob, Error { std::move (problem) });
    return lastJob;
}

int Session::Impl::startJob (std::string what, std::vector<TrackId> tracks, std::function<Status (const Track&, const std::function<bool (double)>&)> work)
{
    struct Shared
    {
        std::vector<TrackId> tracks;
        std::function<Status (const Track&, const std::function<bool (double)>&)> work;
        std::atomic<std::size_t> next { 0 }, done { 0 };
        std::atomic<int> failed { 0 }, runners { 0 };
        std::mutex mutex;
        std::string firstProblem;
    };

    const Change change (*this);
    const int id = ++lastJob;
    const auto control = controls[id] = std::make_shared<JobControl>();
    Job job;
    job.id = id;
    job.what = std::move (what);
    now.jobs.push_back (std::move (job));
    touch();

    const auto shared = std::make_shared<Shared>();
    shared->tracks = std::move (tracks);
    shared->work = std::move (work);

    // Each holds a whole track in memory, so there aren't many at a time however many processors there are.
    constexpr int most = 4;
    const int runners = std::clamp ((int) std::min<std::size_t> (shared->tracks.size(), std::thread::hardware_concurrency() / 2), 1, options.startsThreads ? most : 1);
    shared->runners = runners;

    for (int i = 0; i < runners; ++i)
        workers.post ([this, id, control, shared]
        {
            const auto total = (double) std::max<std::size_t> (1, shared->tracks.size());

            for (std::size_t n; ! control->isCanceled && ! isClosing && (n = shared->next++) < shared->tracks.size();)
            {
                giveWay (*control);
                const auto track = library->find (shared->tracks[n]);
                const auto done = track == nullptr ? Status (Error { "it is no longer in the library" })
                                                   : shared->work (*track, [&] (double part)
                                                     {
                                                         if (shared->tracks.size() == 1) control->progress = (float) part;
                                                         giveWay (*control);
                                                         return ! control->isCanceled && ! isClosing;
                                                     });
                if (! done && ! control->isCanceled)
                {
                    ++shared->failed;
                    const std::lock_guard lock (shared->mutex);
                    if (shared->firstProblem.empty()) shared->firstProblem = trackName (*library, shared->tracks[n]) + ": " + done.error().message;
                }
                control->progress = (float) ((double) ++shared->done / total);
            }

            if (--shared->runners > 0) return;
            later ([this, id, control, shared]
            {
                const std::lock_guard lock (shared->mutex);
                const int failed = shared->failed;
                endJob (id, control->isCanceled ? Status (Error { "canceled" })
                            : failed == 0       ? Status (Ok {})
                            : failed == 1       ? Status (Error { shared->firstProblem })
                                                : Status (Error { std::to_string (failed) + " of " + std::to_string (shared->tracks.size()) + " failed. The first: " + shared->firstProblem }));
            });
        });
    return id;
}

void Session::Impl::endJob (int id, Status status)
{
    controls.erase (id);
    const auto job = std::find_if (now.jobs.begin(), now.jobs.end(), [id] (auto& j) { return j.id == id; });
    if (job == now.jobs.end()) return;

    job->isDone = true;
    job->progress = 1;
    if (! status) job->problem = status.error().message;
    log (Kind::job, "", refOf ('j', id) + " " + job->what + (status ? " is done" : ": " + job->problem));

    auto isDone = std::count_if (now.jobs.begin(), now.jobs.end(), [] (auto& j) { return j.isDone; });
    std::erase_if (now.jobs, [&] (auto& j) { return j.isDone && isDone-- > (std::ptrdiff_t) shown; });
}

void Session::Impl::watchJobs()
{
    if (controls.empty() || ! isEvery (0.25, lastJobs)) return;
    for (auto& j : now.jobs)
        if (const auto c = controls.find (j.id); c != controls.end() && std::abs (j.progress - c->second->progress) > 0.002f)
        {
            j.progress = c->second->progress;
            touch();
        }
}

void Session::Impl::giveWay (const JobControl& control) const
{
    if (! options.startsThreads) return;
    // After a while it goes on nevertheless: the load may come from another program, and would never end.
    for (int i = 0; i < 50 && engine.snapshot().load > busy && ! control.isCanceled && ! isClosing; ++i)
        std::this_thread::sleep_for (std::chrono::milliseconds (100));
}
}
