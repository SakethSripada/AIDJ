#include "SessionImpl.h"
#include "control/script/Values.h"
#include "critic/Suggest.h"
#include "dsp/core/Numbers.h"
#include "plan/Styles.h"
#include <algorithm>
#include <cmath>

/** Hearing mixes before the audience does. All of it runs on whatever thread asks, never on the session's. */
namespace aidj::session
{
using control::refOf;

namespace
{
constexpr int mostAtOnce = 2;

struct Place
{
    explicit Place (std::atomic<int>& c) : count (c), isFree (++c <= mostAtOnce) {}
    ~Place()                                                { --count; }
    std::atomic<int>& count;
    const bool isFree;
};
}

Result<critic::Audition> Session::Impl::audition (int mix, const std::string& script, bool keepAudio, const std::function<bool (double)>& keepGoing)
{
    const Place place (auditions);
    if (! place.isFree) return Error { "two auditions are running already; try again when one is done" };

    std::shared_ptr<const plan::SetPlan> current;
    critic::AuditionRequest request;
    {
        const std::lock_guard lock (mutex);
        current = now.plan;
    }

    request.plan = *current;
    if (! script.empty())
    {
        auto edited = control::edit ({ *current, *library, script, "audition", "" });
        if (! edited) return edited.error();
        request.plan = std::move (edited->plan);
    }

    // With a script but no mix, it is about the mix that the script changes.
    if (mix == 0)
        for (auto& m : request.plan.mixes) if (const auto* old = current->mix (m.id); old == nullptr || ! (*old == m)) { mix = m.id; break; }
    if (request.plan.mix (mix) == nullptr) return Error { mix == 0 ? "say which mix to listen to" : "there is no " + refOf ('x', mix) };

    request.mix = mix;
    request.keepAudio = keepAudio;
    auto heard = critic::audition (request, sources(), [&] (double part) { return ! isClosing && (! keepGoing || keepGoing (part)); });

    if (heard && script.empty())
    {
        const Change change (*this);
        const auto isSame = [&] (int item) { const auto *a = current->item (item), *b = now.plan->item (item); return a != nullptr && b != nullptr && *a == *b; };
        const auto *before = current->mix (mix), *after = now.plan->mix (mix);
        if (after != nullptr && *before == *after && isSame (after->from) && isSame (after->to))
        {
            now.reports[mix] = heard->report;
            touch();
        }
    }
    return heard;
}

/** Mixes that nobody has listened to yet, one after another and in the order in which they come. */
void Session::Impl::listenAhead()
{
    if (! options.startsThreads || isListening || now.timeline == nullptr || engine.snapshot().load > 0.5f) return;

    for (auto& m : now.timeline->mixes)
    {
        if (now.reports.count (m.id) > 0 || (stage.isRunning() && m.start <= stage.fence())) continue;
        const auto* mix = now.plan->mix (m.id);
        const auto *from = mix != nullptr ? now.plan->item (mix->from) : nullptr, *to = mix != nullptr ? now.plan->item (mix->to) : nullptr;
        // What isn't in memory yet will be when it gets closer.
        if (from == nullptr || to == nullptr || sounds.find (from->track) == nullptr || sounds.find (to->track) == nullptr) continue;

        isListening = true;
        workers.post ([this, id = m.id]
        {
            const auto heard = audition (id, {}, false, {});
            later ([this, id, isDone = (bool) heard]
            {
                isListening = false;
                if (! isDone && now.plan->mix (id) != nullptr) now.reports[id].mix = id;       // tried once is enough
            });
        });
        return;
    }
}

Result<std::vector<Session::Suggestion>> Session::Impl::suggest (int from, TrackId to, const std::string& wanted, int count, const std::function<bool (double)>& keepGoing)
{
    const Place running (auditions);
    if (! running.isFree) return Error { "two auditions are running already; try again when one is done" };
    count = std::clamp (count, 1, 8);

    critic::SuggestRequest request;
    {
        const std::lock_guard lock (mutex);
        request.plan = *now.plan;
        const auto* item = now.plan->item (from);
        if (item == nullptr) return Error { "there is no " + refOf ('i', from) + " in the plan" };

        // By the time that it is found, tried and written down, some music has passed.
        constexpr double needed = 30;
        if (const auto* place = stage.isRunning() ? now.timeline->find (from) : nullptr)
        {
            const auto beat = stage.beatAt (stage.fence() + (Frame) (needed * engine.config().sampleRate));
            if (beat > place->endBeat) return Error { refOf ('i', from) + " is nearly over; choose the item after it, or use 'cut' or 'echo out' by hand" };
            request.earliestBar = beat > place->startBeat ? place->trackBeatAt (beat) / 4 : 0;
        }
    }

    const auto* item = request.plan.item (from);
    request.from = from;

    // The wish is a style, or else words and filters for the library.
    library::Query query;
    if (const auto* style = plan::findStyle (dsp::trimmed (wanted)); style != nullptr && ! dsp::trimmed (wanted).empty()) request.style = style->name;
    else query.text = wanted;

    std::vector<TrackId> candidates { to };
    if (to == 0)
    {
        query.after = item->track;
        query.sort = library::SortBy::fit;
        query.limit = count + 12;
        candidates.clear();
        for (auto& match : library->search (query).items)
        {
            const auto isPlanned = std::any_of (request.plan.items.begin(), request.plan.items.end(), [&] (auto& i) { return i.track == match.track->id; });
            if (! isPlanned && ! match.track->isMissing && match.track->analysis != nullptr && (int) candidates.size() < count) candidates.push_back (match.track->id);
        }
        if (candidates.empty()) return Error { "nothing in the library fits after " + trackName (*library, item->track) + (query.text.empty() ? "" : " and '" + query.text + "'") };
    }

    std::vector<std::pair<TrackId, critic::Suggested>> all;
    std::string problem;
    for (std::size_t i = 0; i < candidates.size(); ++i)
    {
        request.to = candidates[i];
        request.count = to != 0 ? count : 1;
        request.renders = to != 0 ? 6 : 2;
        const auto found = critic::suggest (request, sources(), [&] (double part) { return ! isClosing && (! keepGoing || keepGoing (((double) i + part) / (double) candidates.size())); });
        if (! found) { problem = found.error().message; continue; }
        for (auto& s : *found) all.emplace_back (candidates[i], s);
    }

    if (all.empty() && ! problem.empty()) return Error { problem };
    std::stable_sort (all.begin(), all.end(), [] (auto& a, auto& b) { return a.second.score > b.second.score; });
    if ((int) all.size() > count) all.resize ((std::size_t) count);

    // A track that comes next already stays the item it is, or it would be there twice.
    const auto* next = request.plan.after (from);
    std::vector<Suggestion> result;
    const auto number = [] (double x) { return dsp::printNumber (x, 2); };
    for (auto& [id, s] : all)
    {
        const bool isNext = next != nullptr && next->track == id;
        const auto target = isNext ? refOf ('i', next->id) : refOf ('t', id);
        auto script = "mix(" + refOf ('i', from) + ", " + target + ", at=" + number (s.mix.atBar + 1) + ", in=" + number (s.mix.inBar + 1) + ", len=" + number (s.mix.bars)
                      + ", switch=" + number (s.mix.switchBar + 1) + (s.mix.style.empty() ? "" : ", style='" + s.mix.style + "'");
        script += ")";

        // What concerns the whole track is said when it is added, and mix() then finds it there.
        const auto beats = [&] { return std::string (s.tempoRatio == 1 ? "normal" : s.tempoRatio < 1 ? "half" : "double"); };
        if (isNext)
        {
            if (s.semitones != next->semitones)     script += "; " + target + ".key = " + std::to_string (s.semitones);
            if (s.tempoRatio != next->tempoRatio)   script += "; " + target + ".beats = " + beats();
        }
        else if (s.semitones != 0 || s.tempoRatio != 1)
            script = "add(" + refOf ('t', id) + ", after=" + refOf ('i', from) + (s.semitones != 0 ? ", key=" + std::to_string (s.semitones) : "")
                     + (s.tempoRatio == 1 ? "" : s.tempoRatio < 1 ? ", beats=half" : ", beats=double") + "); " + script;
        result.push_back ({ std::move (script), trackName (*library, id) + ": " + s.reason, (float) s.score });
    }
    return result;
}
}
