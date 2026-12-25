#include "booth/Deck.h"
#include <algorithm>
#include <cmath>
#include <numbers>

/** Following the tempo and the beats of the set, and the tempo fader. */
namespace spritz::booth
{
namespace
{
using Sync = DeckStatus::Sync;

constexpr double wideBend = 0.04, fineBend = 0.01, mostBend = 0.08;
}

/** Beats of the track to one of the set. 174 goes with 87 as two to one. */
double Deck::ratioFor (double bpm) const
{
    const double r = ownBpm() / bpm;
    return r > std::numbers::sqrt2 ? 2.0 : r < 1 / std::numbers::sqrt2 ? 0.5 : 1.0;
}

Deck* Deck::reference() const
{
    Deck* best = nullptr;
    const auto rank = [] (const Deck& d) { return std::tuple (d.state().followsTempo, d.givesTempo, d.heardFor()); };

    for (const auto& d : desk.decks)
        if (d.get() != this && d->state().isPlaying && ! d->isPreviewing() && d->hasGrid() && d->isAudible() && (best == nullptr || rank (*d) > rank (*best)))
            best = d.get();

    return best;
}

bool Deck::agreeOnTempo()
{
    if (wanted == Sync::off || ! grid.isValid()) return false;
    const bool isNew = std::exchange (isFresh, false);

    if (desk.link.planIsRunning())
    {
        ratio = ratioFor (desk.link.bpm());
        setSync (true, now->locksPhase);
        return true;
    }

    auto* const other = reference();
    if (other != nullptr && ! other->state().followsTempo) other->leadSet();

    if (other == nullptr && isNew)
    {
        // The first track of all plays as it is, and those that come later go by it.
        ratio = 1;
        desk.link.setTempo (ownBpm());
    }
    else ratio = ratioFor (desk.link.bpm());

    setSync (true, now->locksPhase);
    return other != nullptr;
}

void Deck::leadSet()
{
    if (! now->followsTempo)
    {
        ratio = 1;
        setSync (false, false);
    }

    const double bpm = tempo() * grid.bpmAt (beatAt (now->seconds)) / ratio;
    if (now.send (engine::AlignSet { (std::uint8_t) index })) desk.link.expectTempo (bpm);
}

void Deck::setSync (bool follow, bool lock)
{
    const double before = tempo();
    now.send (engine::SetSync { (std::uint8_t) index, follow, lock, (float) ratio }, [&] (DeckNow& n)
    {
        // Letting go of the set keeps its tempo.
        if (n.followsTempo && ! follow) ownRate = before;
        n.followsTempo = follow && grid.isValid();
        n.locksPhase = n.followsTempo && lock;
        if (lock) n.phaseOffset = 0;
    });
}

/** A deck that stands still has no phase to be off by, so it is as good as in sync again. */
void Deck::restoreLock()
{
    if (wanted == Sync::beat && grid.isValid() && ! now->locksPhase) setSync (true, true);
}

//==============================================================================
bool Deck::pressSync (int argument, Hand hand)
{
    if (track == nullptr)
    {
        wanted = wanted == Sync::off ? argument == 2 ? Sync::tempo : Sync::beat : Sync::off;
        return true;
    }

    if (! grid.isValid()) return refuse ("The beats of this track aren't known yet");
    if (! take (hand)) return false;

    const bool isOn = now->followsTempo && (argument == 2 ? ! now->locksPhase : now->locksPhase);

    if (isOn && argument != 1)
    {
        wanted = Sync::off;
        setSync (false, false);
        return true;
    }

    syncNow (argument == 2 ? Sync::tempo : Sync::beat);

    if (argument == 1)
    {
        wanted = Sync::off;
        setSync (false, false);
    }

    const double difference = tempo() - 1;
    if (std::abs (difference) > (double) tempoRange + 1.0e-6)
        say ("Plays " + std::to_string (std::lround (std::abs (difference) * 100)) + (difference > 0 ? " % faster" : " % slower") + " to follow the set");
    return true;
}

void Deck::syncNow (Sync how)
{
    wanted = how;

    if (now->isPlaying && ! desk.link.planIsRunning())
    {
        isFresh = false;
        auto* const other = reference();
        if (other == nullptr)                           leadSet();
        else if (! other->state().followsTempo)         other->leadSet();
        if (other != nullptr) ratio = ratioFor (desk.link.bpm());
    }
    else ratio = ratioFor (desk.link.bpm());

    setSync (true, how == Sync::beat);
}

//==============================================================================
bool Deck::setTempo (double rate, Hand hand)
{
    if (track == nullptr || ! std::isfinite (rate) || ! mayPlay (hand)) return false;

    // Following the set may have brought the deck out of the range of its fader, which then moves it back in.
    const double present = tempo(), range = (double) tempoRange;
    rate = std::clamp (rate, std::min (1 - range, present), std::max (1 + range, present));

    if (now->followsTempo)
    {
        if (hand == Hand::agent && desk.tempoHeldBy == Hand::person) return refuse ("The human holds the tempo");
        desk.tempoHeldBy = hand;
        isFresh = false;
        desk.link.setTempo (rate * grid.bpmAt (beatAt (now->seconds)) / ratio);
        return true;
    }

    if (! take (hand)) return false;
    ownRate = rate;
    return now.send (engine::SetRate { (std::uint8_t) index, rate }, [&] (DeckNow& n) { if (n.isPlaying) n.rate = rate; });
}

void Deck::setTempoRange (float range)
{
    if (range > 0 && range <= 1) tempoRange = range;
}

void Deck::bendAsHeld()
{
    double sum = 0;

    for (auto h = holds.begin(); h != holds.end(); ++h)
    {
        if (h->release != Hold::Release::endBend) continue;
        // The same button under two hands is one button.
        if (std::any_of (holds.begin(), h, [&] (const Hold& o) { return o.button == h->button && o.argument == h->argument; })) continue;
        sum += (h->argument == 1 ? fineBend : wideBend) * (h->button == Button::bendDown ? -1 : 1);
    }

    bend = std::clamp (sum, -mostBend, mostBend);
    now.send (engine::Bend { (std::uint8_t) index, (float) bend });
}
}
