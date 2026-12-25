#include "LiveSource.h"

namespace spritz::ui
{
LiveSource::LiveSource (std::shared_ptr<session::Session> s)
    : session (std::move (s)), library (session->library()), booth (session->booth()), current (session->state()), pictures (session->cache())
{
    listener = library.addListener ([this] (const std::vector<TrackId>& ids) { libraryChanged (ids); });
    renewCrates();
}

LiveSource::~LiveSource()                       { library.removeListener (listener); }

void LiveSource::act (std::function<Status()> work)
{
    acts.run (std::move (work), [this] (const Status& status) { tell (status); });
}

void LiveSource::tell (const Status& status)    { if (! status && onProblem) onProblem (status.error().message); }

//==============================================================================
void LiveSource::prepare (double rate, int maxFrames)
{
    auto& loop = session->audio();
    loop.prepare (rate, maxFrames);
    previewer.prepare (rate, maxFrames);
    cardRate = rate;

    // The time of a block is when its beginning is heard. Its last frame comes a block later.
    latency = maxFrames / rate + loop.latencyFrames() / session->engine().config().sampleRate;
    booth.setLatency (latency, devices::steadyNow);
}

void LiveSource::process (const session::AudioLoop::Buses& buses, int frames, std::uint64_t heardAt) noexcept
{
    session->audio().process (buses, frames, heardAt);
    if (buses.cue[0] != nullptr) previewer.addTo (buses.cue[0], buses.cue[1], frames);
    if (isEnding.load (std::memory_order_relaxed)) fadeAll (buses, frames);
}

void LiveSource::fadeAll (const session::AudioLoop::Buses& buses, int frames) noexcept
{
    const float start = endGain.load (std::memory_order_relaxed), step = (float) (1.0 / cardRate);
    const auto fade = [=] (float* channel)
    {
        if (channel == nullptr) return;
        for (int i = 0; i < frames; ++i)
        {
            const float gain = std::max (0.0f, start - step * (float) i);
            channel[i] *= gain * gain;
        }
    };
    for (auto* bus : { &buses.master, &buses.cue, &buses.booth }) for (auto* channel : *bus) fade (channel);
    endGain.store (std::max (0.0f, start - step * (float) frames), std::memory_order_relaxed);
}

void LiveSource::advance (double)
{
    // Drawn now, seen when the screen shows the next picture.
    constexpr double untilSeen = 0.012;

    auto& engine = session->engine();
    snapshots.add (engine.snapshot(), latency, engine.config().sampleRate);
    heard = snapshots.at ((double) devices::steadyNow() * 1.0e-9 + untilSeen, [this] (TrackId id) { return library.find (id); });
    current = session->state();

    // A plan that hasn't begun waits at its first beat, while the clock of the engine goes on for whoever plays by hand.
    const bool waits = current->mode == session::Mode::idle || (current->mode == session::Mode::paused && ! heard.isPaused);
    if (waits && ! current->plan->items.empty()
        && std::none_of (heard.decks.begin(), heard.decks.end(), [] (auto& d) { return d.isPlaying; })) heard.beat = 0;
    for (int d = 0; d < engine::maxDecks; ++d) decks[(std::size_t) d] = booth.status (d);

    if (const int newest = session->pads().version(); std::exchange (padsVersion, newest) != newest) pads = session->pads().pads();

    previewer.setVolume (heard.masterValues[(std::size_t) engine::MasterParam::headphoneGain]);
    previewer.collect();
    if (listening != nullptr && listenFrom < 0 && ! previewer.isPlaying()) listening.reset();
}

//==============================================================================
booth::Booth::LoadResult LiveSource::load (int deck, TrackId id, bool evenIfPlaying)
{
    const auto t = library.find (id);
    return t == nullptr ? booth::Booth::LoadResult::notFound : booth.load (deck, t, evenIfPlaying);
}

void LiveSource::startSet()                     { act ([this] { return session->start (person); }); }
void LiveSource::pauseSet (bool on)             { act ([this, on] { return session->pause (on, person); }); }
void LiveSource::endSet()                       { act ([this] { return session->stop (person); }); }
void LiveSource::takeOver()                     { acts.run ([this] { session->takeOver(); }); }
void LiveSource::giveBack()                     { acts.run ([this] { session->giveBack(); }); }
void LiveSource::keepPlaying (int bars)         { act ([this, bars] { return session->keepPlaying (bars, person); }); }
void LiveSource::skipToNext()                   { act ([this] { return session->skipToNext (person); }); }
void LiveSource::setAutopilot (bool on)         { acts.run ([this, on] { session->setAutopilot (on); }); }
void LiveSource::record (bool on)               { act ([this, on] { return session->record (on, person); }); }
void LiveSource::undo()                         { act ([this] { return session->undo (person); }); }
void LiveSource::request (const std::string& t) { acts.run ([this, t] { session->addRequest (t); }); }

void LiveSource::answerProposal (int id, bool yes)
{
    act ([this, id, yes] { return yes ? session->accept (id, person) : session->reject (id, person); });
}

void LiveSource::edit (const std::string& script, const std::string& label, std::function<void (std::string)> done)
{
    session::EditRequest r;
    r.script = script;
    r.label = label;
    r.by = person;
    acts.run ([this, r] { const auto result = session->edit (r); return result ? std::string() : result.error().message; },
              [done = std::move (done)] (std::string problem) { if (done) done (std::move (problem)); });
}

namespace { std::string problemOf (const Status& s)      { return s ? std::string() : s.error().message; } }

void LiveSource::exportTracks (const std::vector<TrackId>& ids, const std::string& file, Done done)
{
    acts.run ([this, ids, file] { return problemOf (library::exportPlaylist (library, ids, file)); }, std::move (done));
}

void LiveSource::exportHistory (const std::string& file, Done done)
{
    acts.run ([this, file]
    {
        const auto latest = library.history (1);
        return latest.empty() ? std::string ("Nothing has been played yet") : problemOf (library::exportHistory (library, latest.front().set, file));
    }, std::move (done));
}

void LiveSource::exportSet (const std::string& file, Done done)
{
    acts.run ([this, file]
    {
        const int number = session->exportSet (file, person);
        for (auto& job : session->state()->jobs) if (job.id == number) return job.problem;
        return std::string();
    }, std::move (done));
}

void LiveSource::pressSample (int slot)
{
    if (session->pads().press (slot)) return;
    const auto& pad = pads[(std::size_t) slot];
    if (! pad.sound.empty()) tell (Error { "Sample " + std::to_string (slot + 1) + ": " + (pad.problem.empty() ? "still loading" : pad.problem) });
}

//==============================================================================
void LiveSource::preview (TrackId id, double from)
{
    const auto t = library.find (id);
    if (t == nullptr) return;
    listening = t;
    listenFrom = juce::jlimit (0.0, 1.0, from) * t->seconds;
    const double engineRate = session->engine().config().sampleRate;

    // Decoding a track takes a second. Clicks on others in the meantime make this one unwanted.
    sounds.run ([this, id] { return session->asset (id, true); },
                [this, number = ++previewNumber, engineRate] (AssetRef asset)
                {
                    if (number != previewNumber || listening == nullptr) return;
                    if (asset == nullptr)
                    {
                        listening.reset();
                        return tell (Error { "This track can't be played" });
                    }
                    previewer.play (std::move (asset), listenFrom, engineRate, listening->analysis != nullptr ? matchingGain (*listening->analysis) : 0.5f);
                    listenFrom = -1;
                });
}

void LiveSource::stopPreview()
{
    ++previewNumber;
    listening.reset();
    previewer.stop();
}

Source::Preview LiveSource::previewed() const
{
    if (listening == nullptr) return {};
    const double seconds = listenFrom >= 0 ? listenFrom : previewer.seconds();
    return { listening->id, seconds / juce::jmax (1.0, listening->seconds) };
}
}
