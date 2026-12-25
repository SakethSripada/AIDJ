#include "Stage.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace spritz::session
{
using engine::CompiledPlan;
using engine::quantum;

namespace
{
constexpr double usualLead = 0.15, longestLead = 4;     // seconds
constexpr double fenceDistance = 1.0;                   // seconds beyond what the engine needs
constexpr double kept = 2;                              // seconds of the past that a plan still has

Frame roundedUp (double frame)          { return (Frame) std::ceil (frame / quantum) * quantum; }

/** Without what is over, which would keep its sound in memory for the rest of the set, and without what begins
    after `until`, so that only what plays hands on its sound to the next plan. */
std::shared_ptr<const CompiledPlan> trimmed (const CompiledPlan& plan, Frame from, Frame until)
{
    auto result = std::make_shared<CompiledPlan> (plan);
    for (auto& deck : result->decks)
        std::erase_if (deck, [&] (const engine::Segment& s)
        {
            const bool goesOnInALoop = s.start < plan.plannedUntil && plan.plannedUntil <= s.end;
            return (s.end < from && ! goesOnInALoop) || s.start >= until;
        });
    return result;
}
}

//==============================================================================
TrackRef Stage::SteadyTracks::find (TrackId id) const
{
    {
        const std::lock_guard lock (mutex);
        for (const auto& t : pinned) if (t->id == id) return t;
    }
    return source.find (id);
}

void Stage::SteadyTracks::pin (std::vector<TrackRef> tracks)
{
    const std::lock_guard lock (mutex);
    pinned.swap (tracks);
}

//==============================================================================
Stage::Stage (engine::Engine& e, Setup s) : engine (e), setup (std::move (s)), steady (setup.tracks), lead (usualLead) {}

Frame Stage::now() const                { return frozenAt ? *frozenAt : engine.snapshot().frame; }
void Stage::freeze()                    { if (! frozenAt) frozenAt = now(); }
double Stage::beatAt (Frame f) const    { return sent.empty() ? 0 : sent.back().plan->tempo.beatAt ((double) f); }
/** The room goes on while the plan is frozen, and a plan that is launched begins in the room. */
Frame Stage::soonest() const            { return roomFrom (lead); }

Frame Stage::validFrom (double leadSeconds) const
{
    return roundedUp ((double) (now() + engine.guard()) + leadSeconds * engine.config().sampleRate);
}

Frame Stage::roomFrom (double leadSeconds) const
{
    return roundedUp ((double) (engine.snapshot().frame + engine.guard()) + leadSeconds * engine.config().sampleRate);
}

Frame Stage::fence() const              { return running ? std::max (anchor + quantum, validFrom (std::max (fenceDistance, lead + 0.5))) : 0; }
bool Stage::isInTime (Frame from) const { return frozenAt || engine.snapshot().frame + engine.guard() <= from; }

Result<plan::Compiled> Stage::compile (const plan::SetPlan& plan, double leadSeconds) const
{
    plan::CompileOptions options;
    options.sampleRate = engine.config().sampleRate;
    options.decks = engine.config().decks;
    options.sample = setup.sample;
    if (! running) return plan::compile (plan, steady, options);

    const auto& playing = sent.back();
    options.asset = setup.asset;
    options.start = anchor;
    options.validFrom = std::max (anchor, validFrom (leadSeconds));
    options.current = trimmed (*playing.plan, 0, options.validFrom);
    options.currentTimeline = playing.timeline;

    if (! isFrozen())
    {
        const auto snapshot = engine.snapshot();
        for (int d = 0; d < options.decks; ++d)
            if (snapshot.decks[(std::size_t) d].isTaken) options.takenDecks |= 1u << d;
    }

    return plan::compile (plan, steady, options);
}

Result<plan::Compiled> Stage::prepare (const plan::SetPlan& plan) const     { return compile (plan, lead); }

Result<plan::Compiled> Stage::play (const plan::SetPlan& plan)
{
    for (double seconds = lead;; seconds *= 2)
    {
        auto compiled = compile (plan, seconds);
        if (! compiled || ! running || isFrozen()) return compiled;

        // This computer was busy with something else. The next attempt allows for more of that.
        if (! isInTime (compiled->plan->validFrom) && seconds < longestLead) continue;
        send (*compiled);
        return compiled;
    }
}

void Stage::send (plan::Compiled& compiled)
{
    const auto snapshot = engine.snapshot();
    const auto keptFrom = snapshot.frame - (Frame) (kept * engine.config().sampleRate);
    auto numbered = std::make_shared<CompiledPlan> (*trimmed (*compiled.plan, keptFrom, std::numeric_limits<Frame>::max()));
    numbered->revision = ++lastNumber;
    compiled.plan = numbered;
    sent.push_back ({ compiled.plan, compiled.timeline });

    std::vector<TrackRef> heard;
    for (const auto& place : compiled.timeline->places)
        if (place.start < fence() && place.end > keptFrom)
            if (auto track = steady.find (place.track)) heard.push_back (std::move (track));
    steady.pin (std::move (heard));

    engine.publish (compiled.plan);
}

Result<plan::Compiled> Stage::launch (const plan::SetPlan& plan, Frame at, std::optional<Continuation> continuation)
{
    plan::CompileOptions options;
    options.sampleRate = engine.config().sampleRate;
    options.decks = engine.config().decks;
    options.sample = setup.sample;
    options.asset = setup.asset;
    options.start = std::max (at / quantum * quantum, roomFrom (0));
    options.validFrom = options.start;

    if (continuation && ! plan.items.empty())
    {
        // For the compiler, the first item has been playing since a moment ago. So it leaves it on its deck and at
        // its tempo, as with any plan that is changed while it is played.
        const std::vector<TempoMap::Point> points { { 0, continuation->bpm, false } };
        auto tempo = TempoMap::make (points, options.sampleRate, (double) options.start);
        if (! tempo) return tempo.error();

        auto current = std::make_shared<CompiledPlan>();
        current->tempo = *tempo;
        current->decks.resize ((std::size_t) options.decks);
        auto timeline = std::make_shared<plan::Timeline>();
        timeline->tempo = *tempo;
        plan::Timeline::Place place;
        place.id = plan.items.front().id;
        place.track = plan.items.front().track;
        place.deck = continuation->deck;
        place.start = place.end = options.start;
        timeline->places.push_back (place);

        options.current = std::move (current);
        options.currentTimeline = std::move (timeline);
        options.validFrom += quantum;
    }
    else
    {
        const auto snapshot = engine.snapshot();
        for (int d = 0; d < options.decks; ++d)
            if (snapshot.decks[(std::size_t) d].isTaken) options.takenDecks |= 1u << d;
    }

    auto compiled = plan::compile (plan, steady, options);
    if (! compiled) return compiled;

    if (engine.snapshot().frame + engine.guard() > compiled->plan->validFrom && lead < longestLead)
    {
        lead *= 2;
        if (continuation) return Error { "the moment to go on has passed" };
        return launch (plan, soonest());
    }

    running = true;
    frozenAt.reset();
    anchor = options.start;
    sent.clear();
    send (*compiled);
    return compiled;
}

void Stage::stop (double fadeSeconds)
{
    if (! running) return;
    running = false;
    frozenAt.reset();
    if (sent.empty()) return;

    // The same music, but it leaves early.
    const auto from = validFrom (lead);
    const auto fade = (Frame) (fadeSeconds * engine.config().sampleRate);
    auto ending = std::make_shared<CompiledPlan> (*trimmed (*sent.back().plan, 0, from));

    for (auto& deck : ending->decks)
        for (auto& segment : deck)
        {
            if (segment.end <= from + fade) continue;
            segment.end = from + fade;
            segment.fadeOut = (float) fade;
        }

    std::erase_if (ending->hits, [from] (auto& h) { return h.at >= from; });
    ending->revision = ++lastNumber;
    ending->validFrom = from;
    ending->plannedUntil = 0;
    sent.clear();
    steady.pin ({});
    engine.publish (std::move (ending));
}

bool Stage::handle (const engine::Event& e)
{
    using Kind = engine::Event::Kind;
    const auto isIt = [&] (const Sent& s) { return s.plan->revision == e.a; };

    if (e.kind == Kind::planAdopted)
    {
        // Whatever came before it is of no use any more, and may hold sound in memory.
        if (const auto found = std::find_if (sent.begin(), sent.end(), isIt); found != sent.end()) sent.erase (sent.begin(), found);
        lead = std::max (usualLead, lead * 0.9);
        return false;
    }

    if (e.kind != Kind::planTooLate) return false;
    if (const auto found = std::find_if (sent.begin(), sent.end(), isIt); found != sent.end() && sent.size() > 1) sent.erase (found);
    lead = std::min (longestLead, lead * 2);
    return running;
}
}
