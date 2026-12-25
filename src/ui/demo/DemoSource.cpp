#include "DemoSource.h"
#include "ui/demo/DemoSet.h"
#include "ui/demo/DemoTracks.h"
#include <cmath>

namespace spritz::ui
{
using engine::DeckParam;
using engine::MasterParam;

DemoSource::DemoSource (Scene scene, int tracks) : collection (scene == Scene::empty ? std::vector<std::shared_ptr<Track>>() : demo::makeCollection (juce::jmax (24, tracks)))
{
    tempos.fill (1.0);
    now.bpm = demo::bpm;

    for (int d = 0; d < engine::maxDecks; ++d)
    {
        auto& values = now.deckValues[(std::size_t) d];
        for (int p = 0; p < engine::numDeckParams; ++p) values[(std::size_t) p] = engine::deckParameters()[(std::size_t) p].defaultValue;
        values[(std::size_t) DeckParam::fader] = 1.0f;
    }
    for (int p = 0; p < engine::numMasterParams; ++p) now.masterValues[(std::size_t) p] = engine::masterParameters()[(std::size_t) p].defaultValue;

    for (std::size_t i = 0; const char* name : { "Impact", "Impact deep", "Crash", "Clap big", "Air horn", "Siren", "Sub drop", "Vinyl stop", "Riser 4", "Riser 8", "Sweep up", "Sweep down" })
    {
        auto& pad = pads[i++];
        pad.sound = pad.name = name;
        pad.isReady = true;
    }

    if (! collection.empty())
    {
        // The music of the set agrees with the reasons that the plan gives.
        for (const std::size_t i : { 0u, 5u })
        {
            auto analysis = std::make_shared<TrackAnalysis> (*collection[i]->analysis);
            analysis->key = Key { 9, true };
            collection[i]->analysis = std::move (analysis);
        }

        using library::Crate;
        const auto shelf = [this] (library::CrateId id, library::CrateId parent, Crate::Kind kind, const char* name, const char* rule = "")
        {
            Crate c;
            c.id = id;
            c.parent = parent;
            c.kind = kind;
            c.name = name;
            c.rule = rule;
            c.position = (int) shelves.size();
            shelves.push_back (std::move (c));
        };
        shelf (1, 0, Crate::Kind::folder, "Playlists");
        shelf (2, 1, Crate::Kind::crate, "Peak time");
        shelf (3, 1, Crate::Kind::crate, "Warm-up");
        shelf (4, 1, Crate::Kind::crate, "Closing");
        shelf (5, 0, Crate::Kind::folder, "Smart");
        shelf (6, 5, Crate::Kind::smart, "High energy", "energy>=8");
        shelf (7, 5, Crate::Kind::smart, "Never played", "played=no");
        for (std::size_t i = 0; i < collection.size(); ++i)
        {
            contents[2 + (library::CrateId) (i % 3)].push_back (collection[i]->id);
            if (collection[i]->analysis->energy >= 8.0f) contents[6].push_back (collection[i]->id);
            if (collection[i]->playCount == 0) contents[7].push_back (collection[i]->id);
        }
        for (auto& c : shelves) c.trackCount = (int) contents[c.id].size();
    }

    setUp (scene);
    follow (0.0);
}

DemoSource::~DemoSource() = default;

void DemoSource::setUp (Scene scene)
{
    const auto manual = [this] (int deck) { return engine::deckParam (deck, DeckParam::cue); };

    if (scene == Scene::empty || scene == Scene::byHand || scene == Scene::looping)
    {
        current = std::make_shared<session::State>();
        now.beat = 417.3;
        if (scene == Scene::empty) { now.beat = 0.0; return; }
        putOn (0, 2, 297.3, true);
        putOn (1, 9, 0.0, false);
        now.deckValues[1][(std::size_t) DeckParam::fader] = 0.0f;
        now.deckValues[1][(std::size_t) DeckParam::cue] = 1.0f;
        if (scene == Scene::looping) setLoop (0, 296, 4);
        return;
    }

    current = demo::makeSet (collection, scene == Scene::fourDecks);
    now.beat = demo::mixBeat - 11.3;
    now.plannedUntil = current->timeline->end;
    now.deckValues[1][(std::size_t) manual (1).index] = 1.0f;

    if (scene == Scene::inMix)          now.beat = demo::mixBeat + 27.4;
    if (scene == Scene::fourDecks)      now.beat = demo::mixBeat + 6.2;

    if (scene == Scene::heldByHand)
    {
        now.beat = demo::mixBeat + 21.0;
        for (auto [p, v] : { std::pair { engine::deckParam (0, DeckParam::mid), 0.35f }, std::pair { engine::deckParam (1, DeckParam::fader), 0.72f }, std::pair { engine::fxAmount (0, engine::Fx::echo), 0.5f } })
            set (p, v);
        setFilter (0, -0.4f);
    }

    if (scene == Scene::takenOver || scene == Scene::givingBack)
    {
        now.beat = demo::mixBeat + 12.6;
        follow (0.0);
        takeOver();
        if (scene == Scene::givingBack) giveBack();
    }

    if (scene == Scene::autopilot)
    {
        current->autopilotIsPlaying = true;
        current->agents[0].lastSeenAt = juce::Time::currentTimeMillis() - 42000;
    }

    calls.clear();
}

void DemoSource::putOn (int deck, std::size_t index, double beat, bool isPlaying)
{
    auto& d = now.decks[(std::size_t) deck];
    const auto& t = collection[index];
    d = {};
    d.track = (std::uint64_t) t->id;
    d.isLoaded = d.isTaken = true;
    d.isPlaying = isPlaying;
    d.followsTempo = d.locksPhase = true;
    d.sourceSeconds = t->analysis->grid.secondsAt (beat);
    d.beat = beat;
    statuses[(std::size_t) deck].track = t;
    statuses[(std::size_t) deck].isTaken = true;
}

session::State& DemoSource::editState()
{
    current = std::make_shared<session::State> (*current);
    return *current;
}

void DemoSource::jumpTo (double beat)
{
    now.beat = beat;
    follow (0.0);
}

void DemoSource::advance (double seconds)
{
    const double elapsed = juce::jlimit (0.0, 0.1, seconds - last);
    last = seconds;
    follow (isRunning ? elapsed : 0.0);
}

void DemoSource::follow (double elapsed)
{
    now.beat += elapsed * now.bpm / 60.0;
    now.frame += (Frame) (elapsed * 44100.0);
    moves.update (current, [this] (TrackId id) { return track (id); });

    for (int d = 0; d < engine::maxDecks; ++d)
    {
        auto& deck = now.decks[(std::size_t) d];
        auto& status = statuses[(std::size_t) d];
        status.isTaken = deck.isTaken;

        if (! deck.isTaken)
        {
            followPlan (d);
            status.playLamp = deck.isPlaying ? booth::DeckStatus::Lamp::on : booth::DeckStatus::Lamp::off;
            continue;
        }
        if (! deck.isLoaded || status.track == nullptr) continue;

        const auto& grid = status.track->analysis->grid;
        if (! deck.isScratching) deck.rate = ! deck.isPlaying ? 0.0 : deck.followsTempo ? now.bpm / grid.bpm() : tempos[(std::size_t) d];
        deck.sourceSeconds = juce::jlimit (0.0, status.track->seconds, deck.sourceSeconds + elapsed * deck.rate);
        deck.beat = grid.beatAt (deck.sourceSeconds);
        if (deck.loopBeats > 0.0 && deck.beat >= deck.loopStart + deck.loopBeats)
        {
            deck.beat -= deck.loopBeats;
            deck.sourceSeconds = grid.secondsAt (deck.beat);
        }
        status.playLamp = deck.isPlaying ? booth::DeckStatus::Lamp::on : booth::DeckStatus::Lamp::slow;
        status.cueLamp = deck.isPlaying ? booth::DeckStatus::Lamp::off : booth::DeckStatus::Lamp::on;
    }

    measure();
}

void DemoSource::followPlan (int d)
{
    auto& deck = now.decks[(std::size_t) d];
    auto& status = statuses[(std::size_t) d];
    const plan::Timeline::Place *playing = nullptr, *next = nullptr;

    if (current->timeline != nullptr)
        for (auto& p : current->timeline->places)
        {
            if (p.deck != d) continue;
            if (p.startBeat <= now.beat && now.beat < p.endBeat)                    playing = &p;
            else if (p.startBeat > now.beat && (next == nullptr || p.startBeat < next->startBeat)) next = &p;
        }

    // The next track is put on its deck as soon as that is free.
    const auto* place = playing != nullptr ? playing : next;
    deck = {};
    status.track = place != nullptr ? track (place->track) : nullptr;
    if (place == nullptr || status.track == nullptr) return;

    const auto& grid = status.track->analysis->grid;
    const double at = juce::jmax (now.beat, place->startBeat);
    deck.track = (std::uint64_t) place->track;
    deck.segment = (std::uint64_t) place->id;
    deck.isLoaded = deck.followsTempo = deck.locksPhase = true;
    deck.isPlaying = playing != nullptr;
    deck.beat = place->path.front().trackBeat + at - place->startBeat;
    deck.sourceSeconds = grid.secondsAt (deck.beat);
    deck.rate = playing != nullptr ? now.bpm / grid.bpm() : 0.0;

    for (int p = 0; p < engine::numDeckParams; ++p)
    {
        const engine::ParamId id { (std::uint8_t) d, (std::uint8_t) p };
        if (now.isHeld (id)) continue;
        const auto value = moves.valueAt (place->id, (std::uint8_t) p, at);
        if (value) now.deckValues[(std::size_t) d][(std::size_t) p] = *value;
        else if (p <= (int) DeckParam::high) now.deckValues[(std::size_t) d][(std::size_t) p] = 1.0f;
        else if (p >= (int) DeckParam::fx)   now.deckValues[(std::size_t) d][(std::size_t) p] = engine::deckParameters()[(std::size_t) p].defaultValue;
    }
}

void DemoSource::measure()
{
    now.masterPeak = {};
    for (int d = 0; d < engine::maxDecks; ++d)
    {
        auto& deck = now.decks[(std::size_t) d];
        deck.peak = deck.peakBeforeFader = {};
        if (! deck.isPlaying || statuses[(std::size_t) d].track == nullptr) continue;
        const auto wave = waveform (statuses[(std::size_t) d].track->id);
        const auto i = (std::size_t) (deck.sourceSeconds * analysis::Waveform::columnsPerSecond / 16.0);
        if (wave->levels.size() < 3 || i >= wave->levels[2].size()) continue;
        const auto& c = wave->levels[2][i];
        const auto v = [&] (DeckParam p) { return now.value (engine::deckParam (d, p)); };
        const float level = juce::jmax ((float) c.low * v (DeckParam::low), (float) c.mid * v (DeckParam::mid), (float) c.high * v (DeckParam::high)) / 255.0f * 0.75f;
        deck.peakBeforeFader = { level, level * 0.94f };
        for (std::size_t s = 0; s < 2; ++s)
        {
            deck.peak[s] = deck.peakBeforeFader[s] * v (DeckParam::fader);
            now.masterPeak[s] = juce::jmax (now.masterPeak[s], deck.peak[s]);
        }
        deck.stemLevel = { 0.4f, 0.4f, 0.4f, 0.4f };
    }
    now.load = 0.14f;
}

//==============================================================================
TrackRef DemoSource::track (TrackId id) const
{
    return id > 0 && id <= (TrackId) collection.size() ? collection[(std::size_t) id - 1] : nullptr;
}

std::shared_ptr<const analysis::Waveform> DemoSource::waveform (TrackId id)
{
    auto& wave = waves[id];
    if (wave == nullptr) if (const auto t = track (id)) wave = std::make_shared<analysis::Waveform> (demo::makeWave (*t));
    return wave;
}

juce::Image DemoSource::artwork (TrackId id)
{
    auto& picture = pictures[id];
    if (picture.isNull() && track (id) != nullptr && id % 9 != 0) picture = demo::makeArtwork (id, 96);
    return picture;
}
}
