#include "engine/deck/Deck.h"
#include <algorithm>
#include <cmath>

/** What a deck does when hands play it. */
namespace spritz::engine
{
namespace
{
constexpr float stopSeconds = 0.003f, jumpOutSeconds = 0.004f, joinSeconds = 0.005f, replaceSeconds = 0.010f;

/** Short, since what is jumped to usually begins with a beat. */
constexpr float jumpInSeconds = 0.001f;
}

void Deck::startLiveStrand (float fadeInSeconds)
{
    if (sound.asset == nullptr) return;

    live = nullptr;
    auto& strand = freeStrand();
    const bool stretches = keyLock && ! motion.isUnsteady();
    strand.startLive (tools, sound, motion, stretches);
    strand.begin (frames (fadeInSeconds));
    live = &strand;
}

void Deck::leaveLiveStrands (const Motion& before, float seconds, Fade::Shape shape)
{
    for (auto& s : strands)
    {
        if (! s->followsHands()) continue;
        s->detach (before);
        if (! s->isLeaving()) s->leave (frames (seconds), 0, shape);
    }

    live = nullptr;
}

void Deck::perform (Motion::Effect effect, const Motion& before)
{
    if (effect == Motion::Effect::retaped && live != nullptr)
    {
        // The stretcher reads far ahead. What it already has of the old tape can't be taken back.
        const Frame changed = std::min (before.nextSeam(), motion.nextSeam());
        if (before.nextSeam() == motion.nextSeam() || changed == Piece::never || ! live->hasRead ((double) changed - 220)) return;

        const auto shape = live->isStretching() ? Fade::Shape::equalPower : Fade::Shape::equalGain;
        leaveLiveStrands (before, joinSeconds, shape);
        startLiveStrand (joinSeconds);
        if (live != nullptr) live->begin (frames (joinSeconds), 0, shape);
        return;
    }

    if (effect != Motion::Effect::moved) return;
    leaveLiveStrands (before, motion.isMoving() ? jumpOutSeconds : stopSeconds);
    if (motion.isMoving()) startLiveStrand (jumpInSeconds);
}

void Deck::setBeatsMoved (double by)
{
    for (auto& s : strands) s->setBeatsMoved (by);
    if (! taken) return;
    motion.setBeatsMoved (by);
    if (slip) shadow.setBeatsMoved (by);
}

Motion Deck::motionOf (const Strand& strand) const
{
    const auto& course = strand.plannedCourse();
    const auto& beats = course.segment().grid;
    const double tape = course.tapeAt (0), way = course.tapeAt (quantum) - tape;
    const double setBeats = tools.time.beatAhead (quantum) - tools.time.beatAhead (0);
    const auto here = (Frame) std::floor (tape);
    const double source = tape + (double) course.pieceAt (here).offset;
    const double beatLength = 60 * tools.sampleRate / beats.bpmAt (beats.beatAt (source / tools.sampleRate));
    const auto loop = course.loopAt (here);

    Motion result (tools.time, beats, tools.sampleRate, strand.sound().asset->frames());
    result.takeOver (source, tape, setBeats > 0 ? way / beatLength / setBeats : 1, way / quantum, loop.length, loop.sourceEnd);
    return result;
}

void Deck::take()
{
    if (taken) return;

    auto* const strand = planStrand();
    taken = true;
    slip = isReturning = false;
    live = nullptr;
    sound = {};
    grid = &noGrid;
    track = 0;
    gain = 1;

    for (auto& s : strands)
        if (s->isWaiting()) s->drop();

    if (strand == nullptr)
    {
        motion = Motion (tools.time, *grid, tools.sampleRate, 0);
        return;
    }

    const auto& course = strand->plannedCourse();
    const auto& segment = course.segment();
    sound = strand->sound();
    sound.gridKeeper = tools.plans.currentRef();
    grid = &segment.grid;
    track = segment.track;
    gain = segment.gain;
    keyLock = segment.pitch == Pitch::keyLocked;

    motion = motionOf (*strand);
    const auto piece = course.pieceAt ((Frame) std::floor (course.tapeAt (0)));

    // It has read ahead, and if the plan jumps in there, it would still be heard.
    if (piece.end != motion.nextSeam() && strand->hasRead ((double) std::min (piece.end, motion.nextSeam()) - 220))
    {
        strand->leave (frames (joinSeconds));
        startLiveStrand (joinSeconds);
        return;
    }

    strand->attach (motion, sound.gridKeeper);
    live = strand;
}

void Deck::apply (const ReturnDeck& c)
{
    if (! taken) return;

    if (live != nullptr && live->isWaiting())
    {
        live->drop();
        live = nullptr;
    }

    for (auto& s : strands)
    {
        if (! s->followsHands()) continue;
        s->detach (motion);
        if (s->isSounding()) live = s.get();
    }

    taken = slip = false;
    isReturning = true;
    returnFade = std::max (frames (joinSeconds), frames (c.fadeSeconds));
    sound = {};
    grid = &noGrid;
}

void Deck::load (ParcelRef parcel)
{
    const auto before = motion;
    leaveLiveStrands (before, stopSeconds);

    for (auto& s : strands)
        if (! s->isIdle() && ! s->isLeaving()) s->leave (frames (stopSeconds));

    taken = true;
    slip = isReturning = false;
    sound = { parcel, parcel->media.asset.get(), parcel };
    grid = &parcel->media.grid;
    track = parcel->media.track;
    gain = parcel->media.gain;

    motion = Motion (tools.time, *grid, tools.sampleRate, sound.asset != nullptr ? sound.asset->frames() : 0);
    motion.takeSettingsFrom (before);
    if (grid->isValid() && grid->secondsAt (0) > 0) motion.jump (0, 0, 0);
}

void Deck::replace (const ParcelRef& parcel)
{
    const Sound next { parcel, parcel->media.asset.get() };

    for (auto& s : strands)
    {
        const bool isTheTrack = s->followsPlan() ? s->plannedCourse().segment().track == parcel->media.track : s->followsHands() && track == parcel->media.track;
        if (! isTheTrack || s->isLeaving() || s->sound().asset == next.asset) continue;

        const bool wasLive = s.get() == live;

        if (s->isWaiting())
        {
            // The plan's are made again at once. For the hands there is still the one that this would have replaced.
            s->drop();
            if (! wasLive) continue;
            const auto before = std::find_if (strands.begin(), strands.end(), [] (auto& x) { return x->followsHands() && x->isSounding(); });
            live = before != strands.end() ? before->get() : nullptr;
            continue;
        }

        auto& strand = freeStrand();
        if (&strand == s.get()) continue;
        strand.startInPlaceOf (*s, tools, next, frames (replaceSeconds), s->isStretching());
        if (wasLive) live = &strand;
    }

    if (taken && track == parcel->media.track)
    {
        sound.keeper = next.keeper;
        sound.asset = next.asset;
    }
}

void Deck::playLike (const Deck& other)
{
    const auto* const strand = other.mainStrand();
    if (! taken || sound.asset == nullptr || (! other.taken && strand == nullptr)) return;

    const auto before = motion;
    motion = other.taken ? other.motion : other.motionOf (*strand);
    motion.useGrid (*grid);
    motion.endScratch();
    motion.bend (0);
    slip = false;
    perform (Motion::Effect::moved, before);
}

void Deck::apply (const Play&)
{
    if (! taken) return;
    const auto before = motion;

    if (slip && ! motion.isMoving() && shadow.isMoving())
    {
        returnToShadow (before);
        return;
    }

    const auto effect = motion.play();
    // Slip that was switched on while the deck stood begins now.
    if (slip && ! before.isMoving() && motion.isMoving()) shadow = motion;
    perform (effect, before);
}

void Deck::apply (const Stop& c)
{
    if (! taken) return;
    const auto before = motion;
    perform (motion.stop ((double) c.brakeSeconds, (double) c.spinRate), before);
}

void Deck::apply (const Jump& c)
{
    if (! taken) return;
    const auto before = motion;
    perform (motion.jump (c.toBeat, c.keepPhaseOf, c.meantAtBeat), before);
}

void Deck::apply (const JumpBy& c)
{
    if (! taken) return;
    const auto before = motion;
    perform (motion.jumpBy (c.beats), before);
}

/** What belongs to the deck rather than to what the hands are doing also holds for the shadow. */
template <typename Change>
void Deck::changeBoth (Change change)
{
    if (! taken) return;
    const auto before = motion;
    if (slip) change (shadow);
    perform (change (motion), before);
}

void Deck::apply (const SetSync& c)
{
    changeBoth ([&] (Motion& m) { return m.setSync (c.followTempo, c.lockPhase, (double) c.ratio); });
}

void Deck::apply (const SetRate& c)     { changeBoth ([&] (Motion& m) { m.setRate (c.rate); return Motion::Effect::none; }); }
void Deck::apply (const Nudge& c)       { changeBoth ([&] (Motion& m) { m.nudge ((double) c.beats); return Motion::Effect::none; }); }
void Deck::apply (const Bend& c)        { changeBoth ([&] (Motion& m) { m.bend ((double) c.amount); return Motion::Effect::none; }); }

void Deck::apply (const SetLoop& c)
{
    if (! taken) return;
    const auto before = motion;

    // The end of a roll. A loop that was on before slip belongs to the shadow too.
    if (slip && ! c.on && motion.loop().isOn && ! shadow.loop().isOn)
    {
        returnToShadow (before);
        return;
    }

    if (slip && ! c.on) shadow.setLoop (false, 0, 0);
    perform (motion.setLoop (c.on, c.startBeat, c.beats), before);
}

void Deck::apply (const SetSlip& c)
{
    if (! taken || c.on == slip) return;
    const auto before = motion;
    slip = c.on;

    if (slip)
    {
        shadow = motion;
        shadow.endScratch();
    }
    else returnToShadow (before);
}

void Deck::returnToShadow (const Motion& before)
{
    // Behind the end of the track there is nothing to return to.
    if (shadow.hasReachedEnd()) return;

    const bool isThere = std::abs (motion.source() - shadow.source()) < 0.5 && motion.mode() == shadow.mode() && motion.loop().isOn == shadow.loop().isOn;
    if (isThere) return;

    motion = shadow;
    perform (Motion::Effect::moved, before);
}

void Deck::apply (const Scratch& c)
{
    if (! taken) return;
    const auto before = motion;
    perform (motion.scratch ((double) c.rate), before);
}

void Deck::apply (const EndScratch&)
{
    if (! taken || motion.mode() != Motion::Mode::scratching) return;
    const auto before = motion;

    if (slip && shadow.isMoving()) returnToShadow (before);
    else                           perform (motion.endScratch(), before);
}
}
