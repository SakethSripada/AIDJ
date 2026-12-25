#include "BoothDesk.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace spritz::midi
{
namespace
{
/** As the window draws hot cues that have no color of their own. */
constexpr std::array<std::uint32_t, numHotCues> usualColors { 0x8bb84a, 0xd8b441, 0xd9583f, 0x3f8fe0, 0xa07bd0, 0x4fb0c0, 0xe29ac6, 0xb0b1b1 };

constexpr std::array tempoRanges { 0.06f, 0.08f, 0.1f, 0.16f, 0.5f };

float meter (const std::array<float, 2>& peak)
{
    const auto p = std::max (peak[0], peak[1]);
    return p <= 0 ? 0 : std::clamp (1 + 20 * std::log10 (p) / 60, 0.0f, 1.0f);
}
}

BoothDesk::BoothDesk (booth::Booth& b, const engine::Engine& e, Rest r) : booth (b), engine (e), rest (std::move (r)) {}

void BoothDesk::refresh() const
{
    using namespace std::chrono;
    const auto now = duration_cast<microseconds> (steady_clock::now().time_since_epoch()).count();
    const auto position = engine.position();
    if (takenAt >= 0 && now - takenAt < 1000 && position == rendered) return;
    latest = engine.snapshot();
    takenAt = now;
    rendered = position;
}

DeckView BoothDesk::deck (int d) const
{
    const auto state = from ([d] (auto& now) { return now.decks[(std::size_t) d]; });
    const auto status = booth.status (d);

    DeckView v;
    v.isLoaded = state.isLoaded;
    v.isPlaying = state.isPlaying;
    v.isTaken = state.isTaken;
    v.sync = status.sync != booth::DeckStatus::Sync::off;
    v.keyLock = state.keyLock;
    v.slip = state.slip;
    v.quantize = status.quantize;
    v.play = status.playLamp;
    v.cue = status.cueLamp;
    v.seconds = state.sourceSeconds;
    v.loopBeats = state.loopBeats;
    v.level = meter (state.peakBeforeFader);

    if (const auto& track = status.track)
    {
        v.length = track->seconds;
        v.bpm = track->analysis ? track->analysis->grid.bpmAt (state.beat) : track->fileBpm;
        for (auto& cue : track->cues)
            if (cue.slot >= 0 && cue.slot < numHotCues)
                v.hotCues[(std::size_t) cue.slot] = cue.color != 0 ? cue.color : usualColors[(std::size_t) cue.slot];
    }
    return v;
}

float BoothDesk::value (engine::ParamId p) const            { return from ([p] (auto& now) { return now.value (p); }); }
void BoothDesk::press (int d, booth::Button b, int a)       { booth.press (d, b, a); }
void BoothDesk::release (int d, booth::Button b, int a)     { booth.release (d, b, a); }
void BoothDesk::set (engine::ParamId p, float value)        { booth.set (p, value); }
void BoothDesk::letGo (engine::ParamId p)                   { booth.letGo (p); }

void BoothDesk::hold (engine::ParamId p)
{
    const auto free = from ([p] (auto& now) { return now.isHeld (p) ? std::nullopt : std::optional (now.value (p)); });
    if (free) booth.set (p, *free);
}

float BoothDesk::filter (int d) const                       { return booth.filter (d); }
void BoothDesk::setFilter (int d, float position)           { booth.setFilter (d, position); }

float BoothDesk::tempo (int d) const
{
    const auto status = booth.status (d);
    return std::clamp ((float) (status.tempo - 1) / status.tempoRange / 2 + 0.5f, 0.0f, 1.0f);
}

void BoothDesk::setTempo (int d, float position)
{
    booth.setTempo (d, 1 + (position * 2.0 - 1) * booth.status (d).tempoRange);
}

void BoothDesk::nextTempoRange (int d)
{
    const auto now = booth.status (d).tempoRange;
    const auto next = std::find_if (tempoRanges.begin(), tempoRanges.end(), [now] (float r) { return r > now + 0.001f; });
    booth.setTempoRange (d, next == tempoRanges.end() ? tempoRanges.front() : *next);
}

void BoothDesk::nudge (int d, double beats)                 { booth.nudge (d, beats); }
void BoothDesk::scratch (int d, float rate)                 { booth.scratch (d, rate); }
void BoothDesk::endScratch (int d)                          { booth.endScratch (d); }
void BoothDesk::seek (int d, double seconds)                { booth.seek (d, seconds); }

void BoothDesk::load (int d)                                { if (rest.load) rest.load (d); }
void BoothDesk::eject (int d)                               { booth.eject (d); }
void BoothDesk::giveBack (int d)                            { booth.giveBack (d); }
void BoothDesk::browse (int rows)                           { if (rest.browse) rest.browse (rows); }
void BoothDesk::browseLists (int rows)                      { if (rest.browseLists) rest.browseLists (rows); }
void BoothDesk::open()                                      { if (rest.open) rest.open(); }
void BoothDesk::sample (int slot, bool isDown)              { if (rest.sample) rest.sample (slot, isDown); }
bool BoothDesk::samplePlays (int slot) const                { return from ([slot] (auto& now) { return (now.samplesPlaying >> slot & 1u) != 0; }); }
float BoothDesk::masterLevel() const                        { return from ([] (auto& now) { return meter (now.masterPeak); }); }
}
