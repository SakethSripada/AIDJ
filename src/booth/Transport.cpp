#include "booth/Deck.h"
#include <algorithm>
#include <cmath>

/** Playing, stopping and moving the playhead. */
namespace spritz::booth
{
namespace { constexpr std::uint8_t number (int deck) { return (std::uint8_t) deck; } }

bool Deck::pressPlay()
{
    if (previewing)
    {
        latchPreview();
        return true;
    }

    // With a hand on the platter it is about what happens when the hand lets go.
    if (now->isScratching && ! isReversing)
    {
        playsAfterPlatter = ! playsAfterPlatter;
        if (playsAfterPlatter)  now.send (engine::Play { number (index) });
        else                    now.send (engine::Stop { number (index), 0 });
        return true;
    }

    settle();
    forgetHolds();

    if (now->isPlaying)
    {
        stop();
        return true;
    }

    if (! now->isBraking && ! isPausedInSlip && isAtEnd()) return refuse ("The track is at its end");
    startPlaying();
    return true;
}

void Deck::startPlaying()
{
    const auto play = [this]
    {
        now.send (engine::Play { number (index) }, [this] (DeckNow& n)
        {
            if (isPausedInSlip) n.seconds = n.slipSeconds;
            n.isPlaying = true;
            n.isBraking = false;
            n.rate = tempo();
        });
        isPausedInSlip = false;
    };

    // Underneath a brake or a pause in slip the track has kept its time.
    if (isPausedInSlip || now->isBraking) return play();

    const bool hasReference = agreeOnTempo();

    if (now->followsTempo && wanted == DeckStatus::Sync::beat)
    {
        if (! hasReference)
        {
            leadSet();
            setSync (true, true);
        }
        else if (quantizes())
        {
            // Which beat was meant is told by what was heard when the button was pressed. The engine then puts the
            // deck in phase with the frame it starts at, from a place where it can't take the wrong beat.
            const double perSecond = desk.link.bpm() / 60;
            const double heardBeat = ratio * (desk.link.snapshot().beat - desk.link.lag() * perSecond), here = beatAt (now->seconds);
            const double way = heardBeat - here, toPhase = way - std::floor (way + 0.5);
            const double start = secondsAt (here + toPhase + ratio * desk.link.lag() * perSecond);
            if (start < length()) jumpExactly (start);
            setSync (true, true);
        }
        else setSync (true, false);
    }

    play();
}

void Deck::stop (double brakeSeconds, double spinRate)
{
    if (! now->isMoving()) return;
    isPausedInSlip = now->slip && now->isPlaying;
    playsAfterPlatter = false;

    now.send (engine::Stop { number (index), (float) brakeSeconds, (float) spinRate }, [&] (DeckNow& n)
    {
        n.isPlaying = false;
        n.isBraking = brakeSeconds > 0;
        if (brakeSeconds <= 0) n.rate = 0;
    });

    if (brakeSeconds <= 0 && ! isPausedInSlip) restoreLock();
}

void Deck::pressBrake (int milliseconds, bool spins)
{
    if (previewing || ! (now->isPlaying || isReversing)) return;
    settle();
    const double seconds = milliseconds > 0 ? milliseconds * 0.001 : (double) (spins ? desk.settings.spinbackSeconds : desk.settings.brakeSeconds);
    stop (std::clamp (seconds, 0.02, 20.0), spins ? -4 : 0);
}

bool Deck::isAtEnd() const
{
    return ! now->isMoving() && now->seconds * desk.link.sampleRate() >= length() * desk.link.sampleRate() - 1;
}

//==============================================================================
bool Deck::seek (double seconds, Hand hand)
{
    if (track == nullptr || ! std::isfinite (seconds) || ! take (hand)) return false;
    settle();
    endPauseInSlip();
    const double last = length() - 1 / desk.link.sampleRate();
    return jumpAsQuantizeSays (std::clamp (seconds, 0.0, std::max (0.0, last)));
}

bool Deck::jumpAsQuantizeSays (double seconds)
{
    if (now->isPlaying && quantizes()) return jumpInPhase (seconds);
    jumpExactly (seconds);
    return true;
}

void Deck::jumpExactly (double seconds)
{
    const double beat = beatAt (seconds), distance = beat - beatAt (now->seconds);

    now.send (engine::Jump { number (index), beat, 0, 0 }, [&] (DeckNow& n)
    {
        n.seconds = seconds;
        if (n.isLooping() && (beat < n.loopStart || beat >= n.loopStart + n.loopBeats)) n.loopBeats = 0;
        // Off the beats of the set the engine only follows its tempo.
        if (n.isPlaying && n.locksPhase && std::abs (distance - std::round (distance)) > 0.002) n.locksPhase = false;
    });
}

/** Lands as far from there as the hand was from the beat, so that the music stays in time. */
bool Deck::jumpInPhase (double seconds)
{
    const double target = beatAt (seconds), meant = beatAt (heard()), here = beatAt (now->seconds);
    const double grain = std::max (1.0, desk.settings.snapBeats);
    const double off = meant - target, wrapped = off - grain * std::floor (off / grain + 0.5);
    double landing = target + wrapped + std::max (0.0, here - meant);
    if (secondsAt (landing) >= length()) return refuse ("Too close to the end of the track");

    now.send (engine::Jump { number (index), target, grain, meant }, [&] (DeckNow& n)
    {
        if (n.isLooping())
        {
            if (target < n.loopStart || target >= n.loopStart + n.loopBeats)    n.loopBeats = 0;
            else landing -= n.loopBeats * std::floor ((landing - n.loopStart) / n.loopBeats);
        }
        n.seconds = secondsAt (landing);
    });
    return true;
}

bool Deck::jumpBy (double beats)
{
    settle();
    const double landing = beatAt (now->seconds) + beats, end = now->isLooping() ? now->loopStart + now->loopBeats + beats : landing;
    constexpr double farthestBeforeStart = -32;
    if (landing < farthestBeforeStart) return refuse ("That is before the start of the track");
    if (secondsAt (end) >= length())   return refuse ("That is behind the end of the track");

    if (now->isLooping())
    {
        loop.in += beats;
        loop.out += beats;
    }

    return now.send (engine::JumpBy { number (index), beats }, [&] (DeckNow& n)
    {
        n.seconds = secondsAt (landing);
        n.loopStart += beats;
    });
}

bool Deck::nudge (double beats, Hand hand)
{
    if (track == nullptr || ! std::isfinite (beats) || ! take (hand)) return false;

    if (! now->isMoving())
    {
        jumpExactly (std::clamp (secondsAt (beatAt (now->seconds) + beats), 0.0, length()));
        return true;
    }

    return now.send (engine::Nudge { number (index), (float) beats });
}

//==============================================================================
void Deck::settle()
{
    if (isHeld (Hold::Release::endRoll))
    {
        for (auto& h : holds)
            if (h.release == Hold::Release::endRoll) h.release = Hold::Release::nothing;
        endRoll();
    }

    if (isReversing) endReverse();
}

void Deck::startSlip()
{
    if (now->slip) return;
    loopUnderSlip = now->loopBeats;
    loopStartUnderSlip = now->loopStart;
    now.send (engine::SetSlip { number (index), true }, [] (DeckNow& n) { n.slip = true; n.slipSeconds = n.seconds; });
}

void Deck::armSlip()
{
    if (wantsSlip) startSlip();
}

/** The deck goes to where the track would have been, unless that is behind its end. */
void Deck::dropSlip()
{
    if (! now->slip) return;
    const bool returns = now->slipSeconds < length();

    now.send (engine::SetSlip { number (index), false }, [&] (DeckNow& n)
    {
        n.slip = false;
        if (! returns) return;
        n.seconds = n.slipSeconds;
        n.loopStart = loopStartUnderSlip;
        n.loopBeats = loopUnderSlip;
        if (isPausedInSlip) n.isPlaying = true;
    });
    isPausedInSlip = false;
}

/** The deck is moved while it stands, so where the track would have been doesn't matter any more. */
void Deck::endPauseInSlip()
{
    if (! isPausedInSlip) return;
    const double here = now->seconds;
    dropSlip();
    stop();
    jumpExactly (here);
    armSlip();
}
}
