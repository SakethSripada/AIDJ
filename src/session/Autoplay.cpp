#include "SessionImpl.h"
#include "control/script/Values.h"
#include "plan/Styles.h"
#include <algorithm>
#include <cmath>

/** When the plan runs out and nobody does anything about it, the autopilot adds the next track. */
namespace spritz::session
{
using control::refOf;

namespace
{
constexpr double runwayIsShort = 300;                       // seconds: agents and people are told
constexpr double autopilotSteps = 90;                       // the autopilot plans one more track
constexpr double lastMoment = 25;                           // it hasn't found one: what plays goes on for longer
constexpr double thinkingEnds = 45;                         // so much has to be left when it is done
}

critic::Sources Session::Impl::sources()
{
    return { *library, [this] (TrackId id) { const auto sound = sounds.load (id); return sound ? *sound : nullptr; },
             [this] (std::string_view name) { return samples.find (name); } };
}

autopilot::Wish Session::Impl::wish() const
{
    autopilot::Wish w;
    w.seed = (std::uint32_t) history.last() + 1;
    w.now = clock() / 1000;

    for (auto& r : now.requests)
    {
        if (! r.answer.empty()) continue;
        library::Query q;
        q.text = r.text;
        q.limit = 1;
        if (const auto found = library->search (q); ! found.items.empty()) w.requested.push_back (found.items.front().track->id);
    }
    return w;
}

void Session::Impl::watchRunway()
{
    const double runway = secondsUntil (now.timeline->end);
    if (runway > runwayIsShort) toldRunway = false;
    else if (! toldRunway)
    {
        toldRunway = true;
        log (Kind::runwayShort, "", std::to_string ((int) std::max (0.0, runway / 60)) + " minutes of music are planned");
    }

    if (! now.autopilotIsOn || runway > autopilotSteps) return;
    if (runway < lastMoment) stretch (16, "nothing else was found in time");
    if (! isThinking) think (options.startsThreads ? std::max (0.0, runway - thinkingEnds) : 0);
}

/** Without threads there is no time for listening to candidates, so rules decide alone. */
void Session::Impl::think (double seconds)
{
    if (isThinking) return;
    isThinking = true;

    const auto plan = now.plan;
    const int last = plan->items.empty() ? 0 : plan->items.back().id;
    double earliest = 0;
    if (const auto* place = last != 0 && stage.isRunning() ? now.timeline->find (last) : nullptr)
    {
        const auto from = stage.now() + (Frame) ((seconds + sounds.expectedSeconds() + 3) * engine.config().sampleRate);
        earliest = std::max (0.0, place->trackBeatAt (stage.beatAt (std::max (from, stage.fence()))) / 4);
    }

    thinker.post ([this, plan, last, earliest, seconds, w = wish()]
    {
        auto step = autopilot->next (*plan, w, earliest, seconds);
        later ([this, last, step = std::move (step)]
        {
            isThinking = false;
            if (! step) { complain ("autopilot", "the autopilot found nothing to play next: " + step.error().message); return; }
            append (*step, last);
        });
    });
}

void Session::Impl::append (const autopilot::Step& step, int lastItem)
{
    // Somebody else may have been quicker.
    const int last = now.plan->items.empty() ? 0 : now.plan->items.back().id;
    if (last != lastItem || now.mode != Mode::playing || ! now.autopilotIsOn) return;
    if (stage.isRunning() && secondsUntil (now.timeline->end) > autopilotSteps) return;

    auto plan = *now.plan;
    auto item = step.item;
    item.id = plan.nextId++;
    item.isAutomatic = true;
    item.author = "autopilot";
    item.why = step.why;
    plan.items.push_back (item);

    if (last != 0)
    {
        auto mix = step.mix;
        mix.id = plan.nextId++;
        mix.from = last;
        mix.to = item.id;
        mix.author = "autopilot";

        // What was free when it was chosen may have been played since.
        if (const auto* place = stage.isRunning() ? now.timeline->find (last) : nullptr; place != nullptr && mix.atBar < barAtFence (*place))
        {
            const double bar = std::ceil (barAtFence (*place));
            mix.bars = std::max (1.0, mix.bars - (bar - mix.atBar));
            mix.switchBar = std::min (mix.switchBar, mix.bars);
            mix.atBar = bar;
        }
        plan.mixes.push_back (mix);
        if (! mix.style.empty() && ! plan::applyStyle (plan.mixes.back(), plan, stage.tracks())) plan.mixes.back().style.clear();
    }

    Revision r;
    r.author = "autopilot";
    r.label = "Next: " + trackName (*library, item.track);
    r.why = step.why;

    if (const auto done = commit (std::move (plan), std::move (r)); ! done)
    {
        complain ("append", "the autopilot's choice can't be played: " + done.error().message);
        return;
    }

    if (now.autopilotIsPlaying) return;
    now.autopilotIsPlaying = true;
    log (Kind::autopilot, "autopilot", "steps in");
}

void Session::Impl::stretch (double bars, const std::string& why)
{
    const auto* place = placeAt (stage.fence());
    auto plan = *now.plan;
    if (place == nullptr || plan.items.empty() || place->id != plan.items.back().id) return;
    if (! autopilot::Autopilot::extend (plan, stage.tracks(), barAtFence (*place), bars)) return;

    Revision r;
    r.author = "autopilot";
    r.label = "Stay on " + trackName (*library, place->track) + " a little longer";
    r.why = why;
    if (const auto done = commit (std::move (plan), std::move (r)); ! done) complain ("stretch", done.error().message);
}
}
