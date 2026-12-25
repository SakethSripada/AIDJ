#include "SessionImpl.h"
#include "session/work/Machine.h"
#include <algorithm>
#include <chrono>
#include <filesystem>

namespace spritz::session
{
namespace
{
std::int64_t soundBudget()
{
    constexpr std::int64_t megabyte = 1 << 20;
    return std::clamp (memoryBytes() / 4, 800 * megabyte, 3000 * megabyte);
}

/** Of a file beside the library, or nothing if the library is only in memory. */
std::string beside (const Options& o, const char* ending)      { return o.libraryFile.empty() || o.libraryFile == ":memory:" ? "" : o.libraryFile + ending; }

int workerCount (const Options& o)      { return o.startsThreads ? std::max (1, (int) std::thread::hardware_concurrency() / 2) : 0; }
}

Session::Impl::Impl (Options o, std::shared_ptr<library::Library> l)
    : options (std::move (o)),
      clock (options.clock ? options.clock : [] { return (std::int64_t) std::chrono::duration_cast<std::chrono::milliseconds> (std::chrono::system_clock::now().time_since_epoch()).count(); }),
      library (std::move (l)),
      models { options.modelFolder },
      cache (options.cacheFolder),
      samples (options.sampleFolder, options.engine.sampleRate),
      events (clock),
      engine (options.engine),
      audio (engine),
      loaders (options.startsThreads ? 2 : 0, Workers::Urgency::normal),
      thinker (options.startsThreads ? 1 : 0, Workers::Urgency::low),
      workers (workerCount (options), Workers::Urgency::low),
      pads (engine, samples, loaders, beside (options, ".pads")),
      sounds ({ *library, [this] (const Track& t) { return loadTrack (t); }, options.engine.sampleRate, soundBudget(),
                [this] (TrackId id)
                {
                    later ([this, id]
                    {
                        const auto asset = sounds.find (id);
                        if (asset == nullptr) return;
                        // If something plays without its stems, it gets them now.
                        booth->replaceSound (id, asset);
                        engine.replaceAsset ((std::uint64_t) id, asset);
                        if (std::find (notLoaded.begin(), notLoaded.end(), id) != notLoaded.end()) mustReplay = true;
                    });
                } }, loaders),
      stage (engine, { *library, [this] (TrackId id) { return sounds.find (id); }, [this] (std::string_view name) { return samples.find (name); } }),
      booth (std::make_unique<booth::Booth> (engine, [this] (TrackRef track, std::function<void (Result<AssetRef>)> done) { sounds.load (track->id, std::move (done)); }, library.get())),
      journal (beside (options, ".session"), options.startsThreads),
      played (options.engine.sampleRate),
      autopilot (std::make_unique<autopilot::Autopilot> (*library, sources()))
{
    now.plan = std::make_shared<const plan::SetPlan>();
    now.timeline = std::make_shared<const plan::Timeline>();

    library->setTagReader (analysis::readTags);

    booth->onTaken = [this] (int deck)
    {
        later ([this, deck] { if (now.mode == Mode::playing) log (Kind::taken, "you", std::string ("deck ") + (char) ('A' + deck)); });
    };
    booth->onTrackEdited = [this] (const Track& track) { later ([this, track] { if (const auto done = library->update (track); ! done) complain ("cues", "a cue couldn't be saved: " + done.error().message); }); };
    booth->beatsUntilPlanned = [this] (int deck)
    {
        const auto s = state();
        const auto beat = engine.snapshot().beat;
        double nearest = 1.0e9;
        if (s->mode == Mode::playing)
            for (auto& p : s->timeline->places) if (p.deck == deck && p.startBeat > beat) nearest = std::min (nearest, p.startBeat - beat);
        return nearest;
    };

    const Change change (*this);
    restore();
    wantSounds();
    touch();
}

Session::Impl::~Impl()
{
    isClosing = true;
    events.close();
    library->removeListener (libraryListener);
    { const std::lock_guard lock (mutex); for (auto& [id, c] : controls) c->isCanceled = true; }
    if (thread.joinable()) thread.join();
    thinker.stop();
    workers.stop();
    loaders.stop();
    if (audio.isRecording()) (void) audio.stopRecording();
    notePlayed (played.finish (*library, setName));
    // Whoever quits in the middle of a set has ended it; only a crash is worth going on after.
    if (now.mode != Mode::idle) journal.close();
}

//==============================================================================
Session::Session (std::unique_ptr<Impl> i) : impl (std::move (i)) {}
Session::~Session() = default;

Result<std::shared_ptr<Session>> Session::create (Options options)
{
    auto library = library::Library::open (options.libraryFile);
    if (! library) return library.error();

    std::error_code problem;
    for (const auto* folder : { &options.cacheFolder })
        if (! folder->empty()) std::filesystem::create_directories (std::u8string (folder->begin(), folder->end()), problem);

    std::shared_ptr<Session> session (new Session (std::make_unique<Impl> (std::move (options), *library)));
    auto& impl = *session->impl;

    // A track that was corrected or analyzed: its deck shows it, and the plan is worked out anew.
    impl.libraryListener = (*library)->addListener ([&impl] (const std::vector<TrackId>& ids)
    {
        impl.later ([&impl, ids]
        {
            for (const auto id : ids) if (const auto track = impl.library->find (id)) impl.booth->updateTrack (track);
            const auto isInPlan = [&] (const plan::Item& i) { return ids.empty() || std::find (ids.begin(), ids.end(), i.track) != ids.end(); };
            if (std::none_of (impl.now.plan->items.begin(), impl.now.plan->items.end(), isInPlan)) return;
            if (impl.stage.isRunning()) impl.mustReplay = true;
            else if (const auto compiled = impl.stage.prepare (*impl.now.plan)) { impl.now.timeline = compiled->timeline; impl.touch(); }
        });
    });

    if (impl.options.startsThreads) impl.thread = std::thread ([&impl] { impl.run(); });
    return session;
}

engine::Engine& Session::engine()                           { return impl->engine; }
booth::Booth& Session::booth()                              { return *impl->booth; }
library::Library& Session::library()                        { return *impl->library; }
AudioLoop& Session::audio()                                 { return impl->audio; }
SamplePads& Session::pads()                                 { return impl->pads; }
std::vector<std::string> Session::sampleNames() const       { return impl->samples.names(); }
Status Session::catchLoop (int deck, int slot)              { return impl->catchLoop (deck, slot); }
analysis::Cache& Session::cache()                           { return impl->cache; }
const Options& Session::options() const                     { return impl->options; }
std::shared_ptr<const State> Session::state() const         { return impl->state(); }

Result<EditResult> Session::edit (const EditRequest& r)     { return impl->edit (r); }
Status Session::undo (const Actor& a)                       { return impl->undo (a); }
Status Session::redo (const Actor& a)                       { return impl->redo (a); }
Status Session::accept (int id, const Actor& a)             { return impl->accept (id, a); }
Status Session::reject (int id, const Actor& a)             { return impl->reject (id, a); }

Session::Fence Session::fence() const
{
    const std::lock_guard lock (impl->mutex);
    const auto frame = impl->stage.fence();
    return { frame, impl->stage.isRunning() ? impl->stage.beatAt (frame) : 0 };
}

engine::Snapshot Session::snapshot() const
{
    auto s = impl->engine.snapshot();
    const std::lock_guard lock (impl->mutex);
    const auto& t = *impl->now.timeline;
    if (impl->stage.isRunning()) return s;

    // The clock of the engine runs even if no plan does.
    s.frame = t.places.empty() ? 0 : t.places.front().start;
    s.beat = t.places.empty() ? 0 : t.places.front().startBeat;
    return s;
}

double Session::runwaySeconds() const
{
    const std::lock_guard lock (impl->mutex);
    const auto& t = *impl->now.timeline;
    if (t.places.empty()) return 0;
    const auto from = impl->stage.isRunning() ? impl->stage.now() : t.places.front().start;
    return std::max (0.0, (double) (t.end - from) / impl->engine.config().sampleRate);
}

Status Session::start (const Actor& a)                      { return impl->start (a); }
Status Session::stop (const Actor& a)                       { return impl->stop (a); }
Status Session::pause (bool on, const Actor& a)             { return impl->pause (on, a); }
void Session::takeOver()                                    { impl->takeOver(); }
void Session::giveBack()                                    { impl->giveBack(); }
Status Session::skipToNext (const Actor& a, std::string_view style)     { return impl->skipToNext (a, style); }
Status Session::keepPlaying (int bars, const Actor& a)      { return impl->keepPlaying (bars, a); }
Status Session::record (bool on, const Actor& a)            { return impl->record (on, a); }

void Session::setRecording (std::string folder, bool isFlac)
{
    const std::lock_guard lock (impl->mutex);
    impl->recordingFolder = std::move (folder);
    impl->recordsFlac = isFlac;
}

//==============================================================================
template <class T>
void Session::Impl::keep (T State::* field, T value)
{
    const Change change (*this);
    if (now.*field == value) return;
    now.*field = std::move (value);
    touch();
    journal.note (now, setName);
}

void Session::setGoal (std::string text)                    { impl->keep (&State::goal, std::move (text)); }
void Session::setNotes (std::string text)                   { impl->keep (&State::notes, std::move (text)); }
void Session::setHouseRules (std::string text)              { impl->keep (&State::houseRules, std::move (text)); }

void Session::setAutopilot (bool on)
{
    const Impl::Change change (*impl);
    impl->keep (&State::autopilotIsOn, on);
    if (! on) impl->now.autopilotIsPlaying = false;
}

void Session::setOpenFolders (std::vector<std::string> folders)       { impl->keep (&State::openFolders, std::move (folders)); }

void Session::openFolder (std::string folder)
{
    const Impl::Change change (*impl);
    auto all = impl->now.openFolders;
    if (std::find (all.begin(), all.end(), folder) == all.end()) all.push_back (std::move (folder));
    impl->keep (&State::openFolders, std::move (all));
}

//==============================================================================
int Session::import (std::vector<std::string> paths, const Actor& by)   { return impl->import (std::move (paths), by); }
int Session::exportSet (std::string file, const Actor& by)              { return impl->exportSet (std::move (file), by); }

int Session::analyze (std::vector<TrackId> tracks, const Actor& by)
{
    const auto what = "analyze " + (tracks.size() == 1 ? trackName (*impl->library, tracks.front()) : std::to_string (tracks.size()) + " tracks");
    if (const auto allowed = mustBe (by, Permission::suggest, "analyze tracks"); ! allowed) return impl->failedJob (what, allowed.error().message);
    return impl->startJob (what, std::move (tracks), [i = impl.get()] (const Track& t, const std::function<bool (double)>& k) { return i->analyzeTrack (t, k); });
}

int Session::separate (std::vector<TrackId> tracks, const Actor& by)
{
    const auto what = "separate " + (tracks.size() == 1 ? trackName (*impl->library, tracks.front()) : std::to_string (tracks.size()) + " tracks");
    if (const auto allowed = mustBe (by, Permission::suggest, "separate tracks"); ! allowed) return impl->failedJob (what, allowed.error().message);
    if (! impl->models.canSeparate()) return impl->failedJob (what, "the model that separates tracks isn't installed");
    return impl->startJob (what, std::move (tracks), [i = impl.get()] (const Track& t, const std::function<bool (double)>& k) { return i->separateTrack (t, k); });
}

void Session::cancelJob (int id)
{
    const std::lock_guard lock (impl->mutex);
    if (const auto found = impl->controls.find (id); found != impl->controls.end()) found->second->isCanceled = true;
}

Result<critic::Audition> Session::audition (critic::Spot spot, const std::string& script, bool keepAudio, const std::function<bool (double)>& keepGoing)
{
    return impl->audition (spot, script, keepAudio, keepGoing);
}

Result<std::vector<Session::Suggestion>> Session::suggest (int from, TrackId to, const std::string& wish, int count, const std::function<bool (double)>& keepGoing)
{
    return impl->suggest (from, to, wish, count, keepGoing);
}

//==============================================================================
std::vector<LogEntry> Session::events (std::uint64_t since, double maxSeconds, const std::function<bool (const LogEntry&)>& wanted, const std::function<bool()>& keepWaiting)
{
    return impl->events.after (since, maxSeconds, wanted, keepWaiting);
}

int Session::addListener (std::function<void()> f)
{
    const std::lock_guard lock (impl->listenerMutex);
    impl->listeners[++impl->lastListener] = std::move (f);
    return impl->lastListener;
}

void Session::removeListener (int number)
{
    std::unique_lock lock (impl->listenerMutex);
    impl->listeners.erase (number);
    // Whoever removes one may destroy what it uses. From within a call, there is nobody to wait for.
    if (std::this_thread::get_id() != impl->callingThread) impl->listenerIsDone.wait (lock, [&] { return impl->calling != number; });
}

AssetRef Session::asset (TrackId id, bool load)
{
    if (! load) return impl->sounds.find (id);
    const auto loaded = impl->sounds.load (id);
    return loaded ? *loaded : nullptr;
}

void Session::step()                                        { impl->step(); }
}
