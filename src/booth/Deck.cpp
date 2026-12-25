#include "booth/Deck.h"
#include "booth/Knobs.h"
#include <algorithm>
#include <cmath>

/** What is pressed and let go of, and what the deck looks like from outside. */
namespace spritz::booth
{
namespace
{
/** Under this the beats of a track are a guess, and snapping to them does harm. */
constexpr float enoughConfidence = 0.3f;

bool worksWithoutTrack (Button b)
{
    return b == Button::sync || b == Button::keyLock || b == Button::quantize || b == Button::loopHalve || b == Button::loopDouble;
}
}

Desk::Desk (engine::Engine& e, const TrackSource* t) : link (e), tracks (t) {}
Desk::~Desk() = default;

Deck::Deck (Desk& d, int i) : index (i), desk (d), now (d.link, i) {}

void Deck::refresh()
{
    now.refresh (grid);

    if (! now->isTaken && now->track != trackInEngine)
    {
        trackInEngine = now->track;
        adopt (desk.tracks != nullptr && trackInEngine != 0 ? desk.tracks->find ((TrackId) trackInEngine) : nullptr);
    }

    // A plan may have left the deck in a loop.
    if (now->isTaken && now->isLooping() && ! isHeld (Hold::Release::endRoll))
        loop = { true, true, now->loopStart, now->loopStart + now->loopBeats };
}

void Deck::tick()
{
    if (isReversing && now->seconds <= 0 && ! isHeld (Hold::Release::endReverse))
    {
        endReverse();
        stop();
        jumpExactly (0);
    }

    // It came to a stop by itself: the end of the track, or of a brake.
    if (std::exchange (wasMoving, now->isMoving()) && ! now->isMoving() && ! isPausedInSlip) restoreLock();

    if (! isAudible())              audibleSince = -1;
    else if (audibleSince < 0)      audibleSince = desk.seconds;

    // With nothing else to be in phase with, where the deck is becomes the beat of the set.
    const double offset = now->phaseOffset;
    const bool isAlone = std::none_of (desk.decks.begin(), desk.decks.end(), [this] (auto& d) { return d.get() != this && d->state().isMoving(); });
    if (offset != 0 && offset == lastOffset && isAlone && bend == 0 && now->isPlaying && now->locksPhase && ! desk.link.planIsRunning())
    {
        leadSet();
        setSync (true, true);
    }
    lastOffset = offset;

    if (needsNewGrid && ! now->isMoving() && ! previewing) applyNewGrid();
    repeatEnd();
}

//==============================================================================
bool Deck::press (Button b, int argument, Hand hand)
{
    notice.clear();
    if (track == nullptr && ! worksWithoutTrack (b))
        return now->isLoaded ? refuse ("The library doesn't know this track") : false;
    if (! mayPlay (hand)) return false;

    auto* hold = findHold (b, argument, hand);
    const bool isFirst = std::none_of (holds.begin(), holds.end(), [&] (const Hold& h) { return h.button == b && h.argument == argument; });

    if (hold == nullptr)
    {
        holds.push_back ({ b, argument, hand });
        hold = &holds.back();
    }

    ++hold->count;
    return act (*hold, isFirst);
}

bool Deck::act (Hold& hold, bool isFirst)
{
    const auto hand = hold.hand;
    const int argument = hold.argument;
    const auto taking = [&] (auto&& action) { return take (hand) && action(); };
    const auto beats = [&] { return argument != 0 ? (double) argument : beatsOf (loopPower); };

    switch (hold.button)
    {
        case Button::play:              return taking ([&] { return pressPlay(); });
        case Button::cue:               return isFirst ? taking ([&] { return pressCue (hold); }) : true;
        case Button::hotCue:            return isFirst || ! previewing ? pressHotCue (hold) : true;
        case Button::clearHotCue:       return clearHotCue (argument);

        case Button::sync:              return pressSync (argument, hand);
        case Button::quantize:          quantize = ! quantize; return true;
        case Button::keyLock:
            if (track != nullptr && ! take (hand)) return false;
            keyLock = ! keyLock;
            return now.send (engine::SetKeyLock { (std::uint8_t) index, keyLock }, [this] (DeckNow& n) { n.keyLock = keyLock; });
        case Button::slip:
            return taking ([&]
            {
                wantsSlip = ! wantsSlip;
                if (wantsSlip)  armSlip();
                else            dropSlip();
                return true;
            });

        case Button::loop:              return taking ([&] { return pressLoop (argument); });
        case Button::loopHalve:         return resizeLoop (-1, hand);
        case Button::loopDouble:        return resizeLoop (1, hand);
        case Button::loopIn:            return isFirst ? pressLoopIn (hold) : true;
        case Button::loopOut:           return isFirst ? pressLoopOut (hold) : true;
        case Button::reloop:            return taking ([&] { return pressReloop(); });
        case Button::roll:              return isFirst ? taking ([&] { return pressRoll (hold); }) : true;
        case Button::moveLoopBack:      return moveLoop (-beats(), hand);
        case Button::moveLoopForward:   return moveLoop (beats(), hand);
        case Button::jumpBack:          return taking ([&] { return jumpBy (-beats()); });
        case Button::jumpForward:       return taking ([&] { return jumpBy (beats()); });

        case Button::nudgeBack:
        case Button::nudgeForward:
        {
            const double seconds = (argument != 0 ? argument : 10) * (hold.button == Button::nudgeBack ? -0.001 : 0.001);
            return nudge (seconds * tempo() * grid.bpmAt (beatAt (now->seconds)) / 60, hand);
        }
        case Button::bendDown:
        case Button::bendUp:
            return taking ([&]
            {
                hold.release = Hold::Release::endBend;
                bendAsHeld();
                return true;
            });

        case Button::reverse:           return isFirst ? taking ([&] { pressReverse (hold); return true; }) : true;
        case Button::brake:             return taking ([&] { pressBrake (argument, false); return true; });
        case Button::spinback:          return taking ([&] { pressBrake (argument, true); return true; });

        case Button::keyDown: case Button::keyUp: case Button::keySync: case Button::keyReset: case Button::headphones:
        case Button::muteStem: case Button::soloStem: case Button::killLow: case Button::killMid: case Button::killHigh:
            break;                      // of the mixer
    }

    return false;
}

void Deck::release (Button b, int argument, Hand hand)
{
    auto* hold = findHold (b, argument, hand);
    if (hold == nullptr || --hold->count > 0) return;

    auto ended = *hold;
    holds.erase (holds.begin() + (hold - holds.data()));

    // Somebody else still holds the same button, and now it depends on them.
    const auto other = std::find_if (holds.begin(), holds.end(), [&] (const Hold& h) { return h.button == b && h.argument == argument; });
    if (other != holds.end())
    {
        const auto count = other->count;
        const auto by = other->hand;
        *other = ended;
        other->count = count;
        other->hand = by;
        return;
    }

    end (ended);
}

void Deck::end (Hold& hold)
{
    using Release = Hold::Release;

    switch (hold.release)
    {
        case Release::endPreview:       if (previewing && ! isHeld (Release::endPreview)) endPreview(); break;
        case Release::backFromSlip:     if (! isHeld (Release::backFromSlip)) { dropSlip(); armSlip(); } break;
        case Release::play:             if (! now->isMoving()) startPlaying(); break;
        case Release::endRoll:          endRoll(); break;
        case Release::endBend:          bendAsHeld(); break;
        case Release::endReverse:       endReverse(); break;
        case Release::setLoopIn:        finishLoopIn(); break;
        case Release::setLoopOut:       finishLoopOut(); break;
        case Release::nothing:          break;
    }
}

void Deck::releaseAll()
{
    for (;;)
    {
        const auto hold = std::find_if (holds.begin(), holds.end(), [] (const Hold& h) { return h.hand == Hand::person; });
        if (hold == holds.end()) break;

        // Nobody let go of CUE in order to play.
        if (hold->release == Hold::Release::play) hold->release = Hold::Release::nothing;
        hold->count = 1;
        release (hold->button, hold->argument, hold->hand);
    }

    if (now->isScratching && ! isReversing) endScratch();
}

Hold* Deck::findHold (Button b, int argument, Hand hand)
{
    const auto found = std::find_if (holds.begin(), holds.end(), [&] (const Hold& h) { return h.button == b && h.argument == argument && h.hand == hand; });
    return found != holds.end() ? &*found : nullptr;
}

bool Deck::isHeld (Hold::Release r) const
{
    return std::any_of (holds.begin(), holds.end(), [r] (const Hold& h) { return h.release == r; });
}

/** Something else begins, so letting go of the buttons does nothing any more. A bend is no matter of where the deck is. */
void Deck::forgetHolds()
{
    for (auto& h : holds)
        if (h.release != Hold::Release::endBend) h.release = Hold::Release::nothing;
}

//==============================================================================
bool Deck::mayPlay (Hand hand)
{
    if (hand == Hand::person || takenBy == Hand::agent || ! now->isTaken) return true;
    return refuse ("The human is playing this deck");
}

bool Deck::take (Hand hand)
{
    if (! mayPlay (hand)) return false;
    if (hand == Hand::person || ! now->isTaken) takenBy = hand;
    if (now->isTaken) return true;

    if (! now.send (engine::TakeDeck { (std::uint8_t) index }, [] (DeckNow& n) { n.isTaken = true; n.slip = false; })) return refuse ("Audio isn't running");

    keyLock = now->keyLock;
    wanted = DeckStatus::Sync::beat;
    wantsSlip = isPausedInSlip = isFresh = false;
    // The plan plays every track in time, at half or double time where that is closer.
    ratio = ratioFor (desk.link.bpm() / std::max (0.1, now->rate));
    if (desk.announceTaken) desk.announceTaken (index);
    return true;
}

void Deck::giveBack()
{
    if (! now->isTaken) return;
    takenBy = Hand::agent;
    if (! desk.link.planIsRunning()) return;

    settle();
    forgetHolds();
    previewing = isPausedInSlip = wantsSlip = false;
    ++lastLoad;
    isLoading = false;
    now.send (engine::ReturnDeck { (std::uint8_t) index, 0.25f }, [] (DeckNow& n) { n.isTaken = n.slip = false; });
}

//==============================================================================
double Deck::length() const
{
    if (asset != nullptr) return (double) asset->frames() / desk.link.sampleRate();
    if (track == nullptr) return 0;
    return track->analysis != nullptr && track->analysis->seconds > 0 ? track->analysis->seconds : track->seconds;
}

double Deck::heard() const
{
    if (! now->isMoving()) return now->seconds;
    double result = now->seconds - now->rate * desk.link.lag();

    if (now->isLooping())
    {
        const double in = secondsAt (now->loopStart), out = secondsAt (now->loopStart + now->loopBeats);
        if (now->seconds >= in && result < in) result += out - in;
    }

    return result;
}

bool Deck::canQuantize() const
{
    if (track == nullptr || ! grid.isValid()) return false;
    return track->analysis == nullptr || track->gridIsLocked || track->analysis->gridConfidence >= enoughConfidence;
}

double Deck::snapped (double seconds) const
{
    if (! quantizes()) return std::clamp (seconds, 0.0, length());

    const double step = desk.settings.snapBeats;
    double beat = step * std::floor (beatAt (seconds) / step + 0.5);
    if (secondsAt (beat) < 0)               beat += step;
    else if (secondsAt (beat) >= length())  beat -= step;
    return secondsAt (beat);
}

double Deck::tempo() const
{
    if (now->followsTempo && grid.isValid()) return desk.link.bpm() * ratio / grid.bpmAt (beatAt (now->seconds));
    return ownRate;
}

bool Deck::isAudible() const                            { return now->isMoving() && desk.knobs->letsThrough (index); }

DeckStatus Deck::status() const
{
    using Lamp = DeckStatus::Lamp;
    using Sync = DeckStatus::Sync;

    DeckStatus s;
    s.track = track;
    s.isLoading = isLoading;
    s.problem = problem;
    s.notice = notice;
    s.cueSeconds = cueSeconds;
    s.loopPower = loopPower;
    s.quantize = quantize;
    s.canQuantize = canQuantize();
    s.isPreviewing = previewing;
    s.tempoRange = tempoRange;
    s.tempo = track != nullptr ? tempo() : 1;
    s.givesTempo = givesTempo;
    s.isTaken = now->isTaken;
    s.takenBy = takenBy;
    s.repeatsItsEnd = repeatsItsEnd && now->isLooping();
    if (loop.hasIn)     s.loopInSeconds = secondsAt (loop.in);
    if (loop.hasOut)    s.loopOutSeconds = secondsAt (loop.out);
    desk.knobs->describe (index, s);

    if (track == nullptr)
    {
        s.sync = wanted;
        return s;
    }

    s.sync = ! now->followsTempo ? Sync::off : now->locksPhase ? Sync::beat : Sync::tempo;

    const bool isPlaying = ! previewing && (now->isPlaying || isReversing || (now->isScratching && playsAfterPlatter));
    s.playLamp = previewing || (isAtEnd() && ! isPlaying) ? Lamp::off : isPlaying ? Lamp::on : Lamp::slow;
    s.cueLamp = isPlaying ? Lamp::off : previewing || std::abs (now->seconds - cueSeconds) * desk.link.sampleRate() <= engine::quantum ? Lamp::on : Lamp::fast;
    return s;
}
}
