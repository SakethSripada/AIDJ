#include "DemoSource.h"
#include <cmath>

// What the decks of the demonstration do when somebody plays them. The real rules are in booth::.
namespace spritz::ui
{
using booth::Button;
using engine::DeckParam;

namespace { std::string name (engine::ParamId p) { return p.isMaster() ? "master " + std::to_string (p.index) : std::to_string (p.scope) + " " + std::to_string (p.index); } }

void DemoSource::setHeld (engine::ParamId p, bool isHeld)
{
    if (p.isMaster())
    {
        now.masterHeld = isHeld ? now.masterHeld | (1u << p.index) : now.masterHeld & ~(1u << p.index);
        return;
    }
    auto& word = now.deckHeld[p.scope][p.index / 64];
    const auto bit = std::uint64_t (1) << (p.index % 64);
    word = isHeld ? word | bit : word & ~bit;
}

void DemoSource::take (int d)       { now.decks[(std::size_t) d].isTaken = true; }

void DemoSource::press (int d, Button b, int argument)
{
    note ("press " + std::to_string (d) + " " + std::string (booth::nameOf (b)) + (argument != 0 ? " " + std::to_string (argument) : ""));
    auto& deck = now.decks[(std::size_t) d];
    auto& status = statuses[(std::size_t) d];
    if (! deck.isLoaded) return;
    const auto& grid = status.track->analysis->grid;
    const auto jumpTo = [&] (double seconds) { take (d); deck.sourceSeconds = juce::jlimit (0.0, status.track->seconds, seconds); deck.beat = grid.beatAt (deck.sourceSeconds); };

    switch (b)
    {
        case Button::play:          take (d); deck.isPlaying = ! deck.isPlaying; break;
        case Button::cue:           take (d); if (deck.isPlaying) { deck.isPlaying = false; jumpTo (status.cueSeconds); } else status.cueSeconds = deck.sourceSeconds; break;
        case Button::sync:          deck.followsTempo = deck.locksPhase = ! deck.followsTempo; break;
        case Button::keyLock:       deck.keyLock = ! deck.keyLock; break;
        case Button::slip:          deck.slip = ! deck.slip; break;
        case Button::quantize:      status.quantize = ! status.quantize; break;
        case Button::loop:
        case Button::roll:
        {
            // As in the booth: another size keeps the loop on, and the same one ends it.
            const int before = status.loopPower;
            const bool wasOn = deck.loopBeats > 0.0;
            if (argument != 0) status.loopPower = argument == booth::oneBeat ? 0 : argument;
            if (wasOn && status.loopPower != before) { deck.loopBeats = booth::beatsOf (status.loopPower); break; }
            if (wasOn) { deck.loopBeats = 0.0; break; }
            setLoop (d, std::floor (deck.beat), booth::beatsOf (status.loopPower));
            break;
        }
        case Button::loopHalve:     status.loopPower = juce::jmax (-5, status.loopPower - 1); if (deck.loopBeats > 0) deck.loopBeats /= 2.0; break;
        case Button::loopDouble:    status.loopPower = juce::jmin (5, status.loopPower + 1); if (deck.loopBeats > 0) deck.loopBeats *= 2.0; break;
        case Button::jumpBack:      jumpTo (grid.secondsAt (deck.beat - argument)); break;
        case Button::jumpForward:   jumpTo (grid.secondsAt (deck.beat + argument)); break;
        case Button::headphones:    set (engine::deckParam (d, DeckParam::cue), now.deckValues[(std::size_t) d][(std::size_t) DeckParam::cue] > 0.5f ? 0.0f : 1.0f); break;
        case Button::muteStem:      set (engine::stemGain (d, (Stem) argument), now.value (engine::stemGain (d, (Stem) argument)) > 0.01f ? 0.0f : 1.0f); break;
        case Button::killLow:
        case Button::killMid:
        case Button::killHigh:      status.isKilled[(std::size_t) ((int) b - (int) Button::killLow)] ^= true; break;
        case Button::soloStem:
            for (int s = 0; s < numStems; ++s) set (engine::stemGain (d, (Stem) s), s == argument ? 1.0f : 0.0f);
            break;

        case Button::hotCue:
        {
            for (auto& c : status.track->cues) if (c.slot == argument) return jumpTo (c.seconds);
            auto changed = *status.track;
            Cue cue;
            cue.slot = argument;
            cue.seconds = grid.secondsAt (std::round (deck.beat));
            changed.cues.push_back (cue);
            updateTrack (changed);
            break;
        }
        case Button::clearHotCue:
        {
            auto changed = *status.track;
            std::erase_if (changed.cues, [&] (auto& c) { return c.slot == argument; });
            updateTrack (changed);
            break;
        }
        default: break;
    }
}

void DemoSource::release (int d, Button b, int argument)
{
    note ("release " + std::to_string (d) + " " + std::string (booth::nameOf (b)) + (argument != 0 ? " " + std::to_string (argument) : ""));
    if (b == Button::roll) now.decks[(std::size_t) d].loopBeats = 0.0;
}

booth::Booth::LoadResult DemoSource::load (int d, TrackId id, bool evenIfPlaying)
{
    note ("load " + std::to_string (d) + " " + std::to_string (id));
    using Result = booth::Booth::LoadResult;
    if (track (id) == nullptr) return Result::notFound;
    if (now.decks[(std::size_t) d].isPlaying && ! evenIfPlaying) return Result::deckIsPlaying;
    putOn (d, (std::size_t) id - 1, 0.0, false);
    return Result::started;
}

void DemoSource::eject (int d)
{
    note ("eject " + std::to_string (d));
    auto& before = ejected[(std::size_t) d];
    if (statuses[(std::size_t) d].track == nullptr)
    {
        if (before.first == 0) return;
        const auto t = track (before.first);
        putOn (d, (std::size_t) before.first - 1, t->analysis->grid.beatAt (before.second), false);
        return;
    }
    if (now.decks[(std::size_t) d].isPlaying) return;
    before = { statuses[(std::size_t) d].track->id, now.decks[(std::size_t) d].sourceSeconds };
    now.decks[(std::size_t) d] = {};
    now.decks[(std::size_t) d].isTaken = true;
    statuses[(std::size_t) d] = {};
}

void DemoSource::copyDeck (int from, int to)
{
    note ("copyDeck " + std::to_string (from) + " " + std::to_string (to));
    if (now.decks[(std::size_t) to].isPlaying || statuses[(std::size_t) from].track == nullptr) return;
    now.decks[(std::size_t) to] = now.decks[(std::size_t) from];
    now.decks[(std::size_t) to].isTaken = true;
    statuses[(std::size_t) to] = statuses[(std::size_t) from];
    for (int s = 0; s < numStems; ++s)
        now.deckValues[(std::size_t) to][engine::stemGain (to, (Stem) s).index] = now.deckValues[(std::size_t) from][engine::stemGain (from, (Stem) s).index];
}

void DemoSource::set (engine::ParamId p, float value)
{
    note ("set " + name (p));
    setHeld (p, true);
    if (p.isMaster()) now.masterValues[p.index] = value;
    else              now.deckValues[p.scope][p.index] = value;
}

void DemoSource::letGo (engine::ParamId p)      { note ("letGo " + name (p)); setHeld (p, false); }
void DemoSource::letGoOfAll()                   { note ("letGoOfAll"); now.deckHeld = {}; now.masterHeld = 0; }

void DemoSource::setFilter (int d, float position)
{
    filters[(std::size_t) d] = position;
    set (engine::deckParam (d, DeckParam::lowPass), position < 0.0f ? 20000.0f * std::pow (0.004f, -position) : 20000.0f);
    set (engine::deckParam (d, DeckParam::highPass), position > 0.0f ? 20.0f * std::pow (400.0f, position) : 20.0f);
}

void DemoSource::setTempo (int d, double rate)          { note ("setTempo " + std::to_string (d)); tempos[(std::size_t) d] = rate; }
void DemoSource::setTempoRange (int d, float range)     { note ("setTempoRange " + std::to_string (d)); statuses[(std::size_t) d].tempoRange = range; }

void DemoSource::seek (int d, double seconds)
{
    note ("seek " + std::to_string (d));
    take (d);
    now.decks[(std::size_t) d].sourceSeconds = seconds;
}

void DemoSource::nudge (int d, double beats)
{
    note ("nudge " + std::to_string (d));
    auto& deck = now.decks[(std::size_t) d];
    take (d);
    deck.phaseOffset += beats;
    deck.sourceSeconds += beats * 60.0 / now.bpm;
}

void DemoSource::scratch (int d, float rate)
{
    if (! now.decks[(std::size_t) d].isScratching) note ("scratch " + std::to_string (d));
    take (d);
    now.decks[(std::size_t) d].isScratching = true;
    now.decks[(std::size_t) d].rate = rate;
}

void DemoSource::endScratch (int d)             { note ("endScratch " + std::to_string (d)); now.decks[(std::size_t) d].isScratching = false; }

void DemoSource::setLoop (int d, double startBeat, double beats)
{
    note ("setLoop " + std::to_string (d));
    take (d);
    now.decks[(std::size_t) d].loopStart = startBeat;
    now.decks[(std::size_t) d].loopBeats = beats;
}

void DemoSource::giveBackDeck (int d)
{
    note ("giveBackDeck " + std::to_string (d));
    if (current->timeline != nullptr) now.decks[(std::size_t) d].isTaken = false;
}

//==============================================================================
void DemoSource::startSet()
{
    note ("startSet");
    editState().mode = session::Mode::playing;
}

void DemoSource::pauseSet (bool on)
{
    note (on ? "pauseSet" : "resumeSet");
    editState().mode = on ? session::Mode::paused : session::Mode::playing;
}

void DemoSource::endSet()
{
    note ("endSet");
    editState().mode = session::Mode::idle;
}

void DemoSource::takeOver()
{
    note ("takeOver");
    editState().mode = session::Mode::handsOn;
    current->giveBackBeat = -1.0;
    for (int d = 0; d < 4; ++d) if (now.decks[(std::size_t) d].isLoaded) take (d);
}

void DemoSource::giveBack()
{
    note ("giveBack");
    editState().giveBackBeat = (std::floor (now.beat / 32.0) + 1.0) * 32.0;
}

void DemoSource::answerProposal (int id, bool yes)
{
    note ((yes ? "accept " : "reject ") + std::to_string (id));
    std::erase_if (editState().proposals, [id] (auto& p) { return p.id == id; });
}

void DemoSource::edit (const std::string& script, const std::string&, std::function<void (std::string)> done)
{
    note ("edit " + script);
    if (done) done ({});
}
}
