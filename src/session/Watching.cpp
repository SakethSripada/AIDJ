#include "SessionImpl.h"
#include "control/script/Values.h"
#include "session/plan/Merge.h"
#include <algorithm>
#include <chrono>

/** What the session does by itself, fifty times a second: it follows the music, and sees to it that what comes is
    there in time. */
namespace spritz::session
{
using control::refOf;

namespace
{
constexpr double loadAhead = 600;                           // seconds
constexpr std::size_t alwaysAhead = 3;                      // tracks, however long they are
}

void Session::Impl::run()
{
    using namespace std::chrono_literals;
    auto next = std::chrono::steady_clock::now();

    while (! isClosing)
    {
        step();
        // Late steps aren't made up for.
        next = std::max (next + 20ms, std::chrono::steady_clock::now() + 5ms);
        std::this_thread::sleep_until (next);
    }
}

bool Session::Impl::isEvery (double seconds, std::int64_t& last) const
{
    const auto time = clock();
    if (last != 0 && time >= last && (double) (time - last) < seconds * 1000) return false;
    last = std::max<std::int64_t> (time, 1);
    return true;
}

void Session::Impl::later (std::function<void()> f)
{
    { const std::lock_guard lock (inboxMutex); inbox.push_back (std::move (f)); }
}

void Session::Impl::emptyInbox()
{
    std::vector<std::function<void()>> all;
    { const std::lock_guard lock (inboxMutex); all.swap (inbox); }
    for (auto& f : all) f();
}

void Session::Impl::step()
{
    booth->tick();
    engine.collect();

    {
        const Change change (*this);
        emptyInbox();
        readEngineEvents();
        noteTakenDecks();

        tryLaunch();
        if (joinIsDue)
            if (const auto joined = tryJoin(); ! joined) complain ("join", "the plan can't go on yet: " + joined.error().message);
        finishHandover();

        if (mustReplay) replay();
        followTheSet();

        if (now.mode == Mode::playing && stage.isRunning())
        {
            rescueWhatIsntLoaded();
            if (isEvery (0.5, lastWatch)) watchRunway();
        }

        if (isEvery (2, lastWanted)) wantSounds();
        if (isEvery (1, lastPosition)) notePosition();
        if (isEvery (10, lastPeople))
        {
            // Who has gone without a word doesn't keep the booth from others.
            const auto longAgo = clock() - 600000;
            for (auto& a : now.agents) if (a.hasBooth && a.lastSeenAt < longAgo) { a.hasBooth = false; touch(); }
        }
        watchJobs();
        listenAhead();
    }

    if (! options.startsThreads)
        for (auto* w : { &loaders, &thinker, &workers }) while (w->runOne()) {}

    tellListeners();
}

void Session::Impl::tellListeners()
{
    if (! hasNews.exchange (false)) return;

    std::vector<int> numbers;
    {
        const std::lock_guard lock (listenerMutex);
        for (auto& [n, f] : listeners) numbers.push_back (n);
        callingThread = std::this_thread::get_id();
    }

    for (const int n : numbers)
    {
        std::function<void()> f;
        {
            const std::lock_guard lock (listenerMutex);
            const auto found = listeners.find (n);
            if (found == listeners.end()) continue;
            f = found->second;
            calling = n;
        }
        f();
        { const std::lock_guard lock (listenerMutex); calling = 0; }
        listenerIsDone.notify_all();
    }
}

//==============================================================================
void Session::Impl::complain (const std::string& key, std::string text)
{
    constexpr std::int64_t pause = 60000;
    auto& last = toldAt[key];
    if (last != 0 && clock() - last < pause) return;
    last = std::max<std::int64_t> (clock(), 1);
    log (Kind::problem, "", std::move (text));
}

void Session::Impl::readEngineEvents()
{
    using E = engine::Event::Kind;
    const auto deckName = [] (std::uint64_t deck) { return std::string ("deck ") + (char) ('A' + deck); };

    for (engine::Event e; engine.nextEvent (e);)
    {
        if (stage.handle (e)) mustReplay = true;

        switch (e.kind)
        {
            case E::starved:        complain ("starved", deckName (e.a) + " had no sound for a moment, since it wasn't loaded"); break;
            case E::badSamples:     complain ("bad", deckName (e.a) + " got damaged sound, which was silenced"); break;
            case E::blockLate:      complain ("late", "this computer was too slow for a moment, and the sound may have dropped out"); break;
            case E::planEnded:      if (now.mode == Mode::playing) complain ("ended", "the planned music is over, so what plays is repeated"); break;
            default:                break;
        }
    }
}

void Session::Impl::noteTakenDecks()
{
    const auto s = engine.snapshot();
    std::uint32_t taken = 0;
    for (int d = 0; d < engine.config().decks; ++d) if (s.decks[(std::size_t) d].isTaken) taken |= 1u << d;
    if (taken == takenDecks) return;
    takenDecks = taken;
    // What comes next needs a deck that is free.
    if (stage.isRunning() && now.mode == Mode::playing) mustReplay = true;
}

void Session::Impl::replay()
{
    mustReplay = false;
    if (! stage.isRunning()) return;
    const auto compiled = stage.play (*now.plan);
    if (! compiled) { complain ("plan", "the plan can't be played: " + compiled.error().message); return; }
    now.timeline = compiled->timeline;
    notLoaded = compiled->notLoaded;
    touch();
}

//==============================================================================
void Session::Impl::followTheSet()
{
    const auto s = engine.snapshot();
    notePlayed (played.look (s, *library, clock() / 1000, setName));
    if (now.mode != Mode::playing || ! stage.isRunning() || handover) return;

    const auto frame = stage.now();
    for (auto& p : now.timeline->places)
        if (! p.isLayer && p.start <= frame && begun.insert (p.id).second)
            log (Kind::itemBegan, "", refOf ('i', p.id) + " " + trackName (*library, p.track));
    for (auto& m : now.timeline->mixes)
        if (m.start <= frame && begun.insert (m.id).second) log (Kind::mixBegan, "", refOf ('x', m.id));
}

void Session::Impl::notePlayed (std::vector<library::Played> tracks)
{
    for (auto& p : tracks) library->notePlayed (p);
}

void Session::Impl::notePosition()
{
    if (now.mode == Mode::idle || ! stage.isRunning()) return;
    const auto* place = placeAt (stage.now());
    if (place == nullptr) return;
    const double bar = place->trackBeatAt (stage.beatAt (stage.now())) / 4;
    journal.note (Journal::Position { place->id, std::max (0.0, bar), now.mode == Mode::playing });
}

void Session::Impl::wantSounds()
{
    if (now.timeline == nullptr) return;
    std::vector<TrackId> order, used;
    const bool runs = stage.isRunning();
    const auto frame = runs ? stage.now() : 0;
    std::size_t ahead = 0;

    for (auto& p : now.timeline->places)
    {
        if (runs && p.end <= frame) continue;
        const double seconds = (double) (p.start - frame) / engine.config().sampleRate;
        if (seconds > loadAhead && ahead >= alwaysAhead) break;
        if (! runs && ahead >= alwaysAhead - 1) break;
        order.push_back (p.track);
        if (! p.isLayer && seconds > 0) ++ahead;
    }

    for (auto& d : engine.snapshot().decks) if (d.track != 0) used.push_back ((TrackId) d.track);
    sounds.want (order, used);
}

/** The next track isn't there although it is due: either it can't be had, or it needs a little longer. */
void Session::Impl::rescueWhatIsntLoaded()
{
    constexpr double due = 6;                               // seconds before it begins

    if (notLoaded.empty()) return;
    const auto isMissing = [&] (TrackId t) { return std::find (notLoaded.begin(), notLoaded.end(), t) != notLoaded.end(); };

    for (auto& p : now.timeline->places)
    {
        if (p.start <= stage.now() || ! isMissing (p.track) || sounds.find (p.track) != nullptr) continue;
        const auto problem = sounds.problem (p.track);
        const auto name = trackName (*library, p.track);
        if (! problem && secondsUntil (p.start) > due) return;

        auto plan = *now.plan;
        Revision r;
        r.author = "autopilot";

        if (problem)
        {
            if (p.isLayer) std::erase_if (plan.layers, [&] (auto& l) { return l.id == p.id; });
            else std::erase_if (plan.items, [&] (auto& i) { return i.id == p.id; });
            tidy (plan, stage.tracks());
            r.label = "Leave out " + refOf (p.isLayer ? 'l' : 'i', p.id);
            complain (name, name + " can't be loaded and is left out: " + *problem);
        }
        else
        {
            if (p.isLayer) return;                          // the set goes on without it
            const auto* playing = placeAt (stage.fence());
            if (playing == nullptr || ! autopilot::Autopilot::extend (plan, stage.tracks(), barAtFence (*playing), 8, playing->id)) return;
            r.label = "Wait 8 bars for " + name;
            complain (name, name + " is still being loaded, so the track before it stays longer");
        }

        if (const auto done = commit (std::move (plan), std::move (r)); ! done) complain ("rescue", done.error().message);
        return;
    }
}
}
