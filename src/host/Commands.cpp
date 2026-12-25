#include "Commands.h"
#include "autopilot/Autopilot.h"
#include "control/script/PlanText.h"
#include "control/script/Values.h"
#include "dsp/core/Numbers.h"
#include "session/set/SetFile.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <ostream>
#include <sstream>
#include <thread>

namespace spritz::host
{
namespace fs = std::filesystem;
using control::refOf;

namespace
{
const session::Actor person;

fs::path absolute (const std::string& utf8)
{
    std::error_code problem;
    return fs::weakly_canonical (fs::absolute (std::u8string (utf8.begin(), utf8.end()), problem), problem);
}

std::string clockText (double seconds)
{
    const auto whole = (long) std::max (0.0, seconds);
    std::ostringstream text;
    text << whole / 3600 << ':' << std::setfill ('0') << std::setw (2) << whole / 60 % 60 << ':' << std::setw (2) << whole % 60;
    return text.str();
}

/** One line that is written again and again. */
class ProgressLine
{
public:
    ProgressLine (std::ostream& o, std::string w) : out (o), what (std::move (w)) {}
    ~ProgressLine()                             { if (last >= 0) out << '\n'; }

    void show (double part)
    {
        const int percent = (int) std::lround (std::clamp (part, 0.0, 1.0) * 100);
        if (percent == last) return;
        last = percent;
        out << '\r' << what << ": " << percent << " %" << std::flush;
    }

private:
    std::ostream& out;
    const std::string what;
    int last = -1;
};

/** Until no job is left, including those that others have started. */
Status waitForJobs (session::Session& session, std::ostream& progress)
{
    std::string problem;
    int shown = 0;

    for (;;)
    {
        const auto state = session.state();
        const session::Job* running = nullptr;
        for (auto& job : state->jobs)
        {
            if (! job.isDone) { if (running == nullptr) running = &job; }
            else if (! job.problem.empty() && job.id > shown) { problem = job.what + ": " + job.problem; shown = job.id; }
        }
        if (running == nullptr) break;

        ProgressLine line (progress, running->what);
        for (const int id = running->id;;)
        {
            const auto now = session.state();
            const auto job = std::find_if (now->jobs.begin(), now->jobs.end(), [id] (auto& j) { return j.id == id; });
            if (job == now->jobs.end() || job->isDone) break;
            line.show (job->progress);
            std::this_thread::sleep_for (std::chrono::milliseconds (50));
        }
    }

    if (! problem.empty()) return Error { problem };
    return Ok {};
}

std::vector<TrackRef> tracksUnder (const library::Library& library, const std::vector<std::string>& paths)
{
    std::vector<TrackRef> result;
    for (auto& match : library.search ({}).items)
        for (auto& p : paths)
        {
            const auto wanted = absolute (p), file = absolute (match.track->path);
            if (std::mismatch (wanted.begin(), wanted.end(), file.begin(), file.end()).first != wanted.end()) continue;
            result.push_back (match.track);
            break;
        }
    return result;
}
}

Status importMusic (session::Session& session, const std::vector<std::string>& paths, Console console)
{
    for (auto& p : paths)
    {
        std::error_code problem;
        if (! fs::exists (absolute (p), problem)) return Error { "there is no " + p };
    }

    session.import (paths, person);
    const auto done = waitForJobs (session, console.progress);
    // A file that can't be read is no reason to give up on the others.
    if (! done) console.progress << done.error().message << '\n';
    console.out << session.library().size() << " tracks in the library\n";
    return Ok {};
}

Status listTracks (session::Session& session, const std::string& search, Console console)
{
    library::Query query;
    query.text = search;
    const auto found = session.library().search (query);
    for (auto& notice : found.notices) console.progress << notice << '\n';

    for (auto& match : found.items)
    {
        const auto& t = *match.track;
        console.out << refOf ('t', t.id) << '\t' << t.artist << (t.artist.empty() ? "" : " - ") << t.title << '\t' << clockText (t.seconds);
        if (const auto* a = t.analysis.get())
            console.out << '\t' << dsp::printNumber (a->grid.bpm(), 1) << " BPM\t" << (a->key ? a->key->camelot() : "no key") << "\tenergy " << dsp::printNumber (a->energy, 0);
        else console.out << "\tnot analyzed";
        console.out << '\n';
    }
    return Ok {};
}

void printPlan (const plan::SetPlan& plan, const plan::Timeline& timeline, const TrackSource& tracks, std::ostream& out)
{
    const double rate = timeline.tempo.sampleRate();
    const auto start = timeline.places.empty() ? 0 : timeline.places.front().start;
    const auto at = [&] (Frame f) { return clockText ((double) (f - start) / rate); };

    for (auto& item : plan.items)
    {
        const auto track = tracks.find (item.track);
        if (const auto* place = timeline.find (item.id)) out << at (place->start) << "  ";
        out << refOf ('i', item.id) << ' ' << refOf ('t', item.track) << ' ' << control::titleOf (track.get()) << "  " << control::itemDetails (item, track.get()) << '\n';
        if (const auto* mix = plan.mixOutOf (item.id))
            if (const auto* place = timeline.findMix (mix->id)) out << at (place->start) << "    " << control::mixLine (*mix) << (mix->why.empty() ? "" : "  # " + mix->why) << '\n';
    }
    out << at (timeline.end) << "  end\n";
}

Status mixFolder (session::Session& session, const std::vector<std::string>& paths, const MixOptions& wanted, Console console)
{
    if (const auto done = importMusic (session, paths, { console.progress, console.progress }); ! done) return done;

    std::vector<TrackId> ids, unanalyzed, whole;
    for (auto& track : tracksUnder (session.library(), paths))
    {
        ids.push_back (track->id);
        if (track->analysis == nullptr) unanalyzed.push_back (track->id);
        if (! track->hasStems) whole.push_back (track->id);
    }
    if (ids.empty()) return Error { "there is no music in there" };

    if (! unanalyzed.empty())
    {
        session.analyze (unanalyzed, person);
        if (const auto done = waitForJobs (session, console.progress); ! done) console.progress << done.error().message << '\n';
    }
    if (wanted.stems && ! whole.empty())
    {
        session.separate (whole, person);
        if (const auto done = waitForJobs (session, console.progress); ! done) return done;
    }

    const critic::Sources sources { session.library(), [&] (TrackId id) { return session.asset (id, true); }, [] (std::string_view) { return AssetRef(); } };
    const autopilot::Autopilot autopilot (session.library(), sources);
    autopilot::Wish wish;
    wish.energy = wanted.energy;
    wish.barsPerTrack = wanted.barsPerTrack;

    auto plan = [&]
    {
        ProgressLine line (console.progress, "plan");
        return autopilot.arrange (ids, wish, [&] (double part) { line.show (part); return true; });
    }();
    if (! plan) return plan.error();

    plan::CompileOptions options;
    options.sampleRate = session.engine().config().sampleRate;
    const auto compiled = plan::compile (*plan, session.library(), options);
    if (! compiled) return compiled.error();
    printPlan (*plan, *compiled->timeline, session.library(), console.out);
    for (const auto id : ids)
        if (std::none_of (plan->items.begin(), plan->items.end(), [&] (auto& i) { return i.track == id; }))
            if (const auto track = session.library().find (id)) console.progress << "left out, as it has no steady beat or can't be read: " << track->title << '\n';
    if (wanted.file.empty()) return Ok {};

    ProgressLine line (console.progress, "render");
    return session::renderToFile (*plan, sources, session.options().engine, wanted.file, [&] (double part) { line.show (part); return true; });
}
}
