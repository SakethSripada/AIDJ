#include "engine/deck/Deck.h"
#include <algorithm>
#include <cmath>

/** What a deck does by itself: following the plan and making sound. See DeckHands.cpp for the rest. */
namespace spritz::engine
{
Deck::Deck (int i, DeckTools& t, const Replacements& r, EventQueue& e) : index (i), tools (t), replacements (r), events (e)
{
    for (auto& s : strands) s = std::make_unique<Strand> (tools.stretchers, index);
}

void Deck::report (Event::Kind kind, std::uint64_t a, std::uint64_t b)
{
    events.push ({ kind, (Frame) tools.time.now(), a, b });
}

Frame Deck::lookAhead() const                           { return tools.stretchers.example().warmUp() + 4 * quantum; }

Strand& Deck::freeStrand()
{
    for (auto& s : strands)
        if (s->isIdle()) return *s;

    // Only a storm of jumps gets here. The one that has faded the furthest is missed the least.
    auto* quietest = strands.front().get();
    for (auto& s : strands)
        if (s.get() != live && (quietest == live || s->level() < quietest->level())) quietest = s.get();

    quietest->drop();
    return *quietest;
}

Strand* Deck::planStrand() const
{
    for (auto& s : strands)
        if (s->followsPlan() && s->isSounding()) return s.get();
    return nullptr;
}

void Deck::planArrived()
{
    const auto& next = tools.plans.nextRef();
    const Frame from = tools.plans.switchAt();

    for (auto& s : strands)
    {
        if (! s->followsPlan() || s->isLeaving()) continue;
        if (! s->plannedCourse().prepareFor (next, index, from) && s->isWaiting() && s->plannedCourse().segment().start >= from)
            s->drop();
    }
}

void Deck::planSwitched()
{
    for (auto& s : strands)
    {
        if (! s->followsPlan() || s->isLeaving() || s->plannedCourse().isOf (tools.plans.currentRef())) continue;
        const auto id = s->plannedCourse().segment().id;
        const float fade = s->plannedCourse().segment().fadeOut;

        if (! s->plannedCourse().switchPlans())
        {
            if (s->isSounding()) report (Event::Kind::segmentEnded, id, (std::uint64_t) index);
            s->leave (fade);
        }
    }
}

void Deck::restart()
{
    if (taken) return;
    for (auto& s : strands) s->drop();
    isStarting = true;
}

void Deck::followPlan()
{
    const double start = tools.time.frameAhead (0), end = tools.time.frameAhead (quantum);
    const double perFrame = quantum / std::max (1.0, end - start);
    const auto waitUntil = [&] (double planFrame) { return (int) std::clamp ((planFrame - start) * perFrame, 0.0, (double) quantum - 1); };

    for (auto& s : strands)
    {
        if (! s->followsPlan() || s->isLeaving()) continue;
        const auto& course = s->plannedCourse();
        if (course.end() == Piece::never) continue;

        const auto& segment = course.segment();
        const double leaves = std::max ((double) (course.end()) - (double) segment.fadeOut, (double) segment.start);
        if (end <= leaves) continue;

        if (s->isSounding()) report (Event::Kind::segmentEnded, segment.id, (std::uint64_t) index);
        s->leave (segment.fadeOut, waitUntil (leaves));
    }

    const double until = tools.time.frameAhead ((double) lookAhead());

    if (const auto& current = tools.plans.currentRef())
        findSegments (current, start, tools.plans.nextRef() ? std::min (until, (double) tools.plans.switchAt()) : until);
    if (const auto& next = tools.plans.nextRef(); next && until > (double) tools.plans.switchAt())
        findSegments (next, (double) tools.plans.switchAt(), until);

    for (auto& s : strands)
    {
        if (! s->followsPlan() || ! s->isWaiting() || s->beginsByItself()) continue;
        const auto& segment = s->plannedCourse().newestSegment();
        const double heard = std::max (s->heardFrom(), start);
        if (heard >= end) continue;

        s->begin (segment.fadeIn, waitUntil (heard));
        report (Event::Kind::segmentStarted, segment.id, (std::uint64_t) index);
    }

    isStarting = false;
}

/** Those of a plan that are heard at some time between two frames and have no strand yet. */
void Deck::findSegments (const ParcelRef& plan, double from, double until)
{
    const auto& decks = plan.plan()->decks;
    if (index >= (int) decks.size()) return;
    const auto& segments = decks[(std::size_t) index];

    // One that is playing at the end of the plan goes on, so it counts for longer than it says.
    const Frame planned = plan.plan()->plannedUntil;
    const auto isOver = [&] (const Segment& s) { return (double) s.end <= from && ! (s.start < planned && planned <= s.end); };

    for (auto s = segments.begin(); s != segments.end() && (double) s->start - (double) s->fadeIn < until; ++s)
    {
        if (isOver (*s)) continue;
        if (std::any_of (strands.begin(), strands.end(), [&] (const auto& x) { return x->followsPlan() && x->plannedCourse().covers (*s); })) continue;
        startSegment (plan, *s, std::max (from, (double) s->start - (double) s->fadeIn));
    }
}

void Deck::startSegment (const ParcelRef& plan, const Segment& segment, double heardFrom)
{
    auto sounding = replacements.soundFor (plan, segment);
    if (sounding.asset == nullptr) return;

    auto& strand = freeStrand();
    const double wait = (heardFrom - tools.time.now()) * quantum / std::max (1.0, tools.time.frameAhead (quantum) - tools.time.now());

    // After a start in the middle there was no time to warm up, so it is made up for at once.
    if (isStarting) tools.spareGrains = 1 << 20;
    strand.startPlanned (tools, std::move (sounding), PlannedCourse (tools.time, plan, segment), heardFrom, wait, segment.pitch == Pitch::keyLocked);

    // The next plan may already be here. Strands that began before it have been told by planArrived().
    if (const auto& next = tools.plans.nextRef(); next && ! strand.plannedCourse().isOf (next))
        strand.plannedCourse().prepareFor (next, index, tools.plans.switchAt());

    if (isReturning && heardFrom <= tools.time.now())
    {
        strand.beginWhenReady (live, returnFade);
        report (Event::Kind::segmentStarted, segment.id, (std::uint64_t) index);
        live = nullptr;
    }
}

void Deck::render (DeckSound& out, float semitones) noexcept
{
    if (! taken) followPlan();

    if (isReturning && ! taken)
    {
        // Nothing is planned here now, so what the hands played ends.
        if (live != nullptr) live->leave (returnFade);
        live = nullptr;
        isReturning = false;
    }

    for (auto& s : strands) s->takeOverIfReady();

    for (auto& s : strands)
    {
        if (s->isIdle()) continue;
        const bool wasStarved = s->isStarved();
        const bool lock = s->followsPlan() ? s->plannedCourse().newestSegment().pitch == Pitch::keyLocked : keyLock;
        const float level = s->followsPlan() ? s->plannedCourse().newestSegment().gain : gain;

        if (s->isSounding() || out.isSilent) out.loadGain = level;
        s->render (tools, { lock, semitones }, out);

        if (! wasStarved && s->isStarved()) report (Event::Kind::starved, (std::uint64_t) index);
    }
}

void Deck::advance() noexcept
{
    const auto before = motion;

    if (taken)
    {
        motion.advance();
        if (slip) shadow.advance();
    }

    // First the one that ends now, so that it goes on from the same frame as the others.

    if (taken && before.isMoving() && ! motion.isMoving())
    {
        if (motion.hasEnded()) report (Event::Kind::deckEnded, (std::uint64_t) index);
        leaveLiveStrands (before, 0.003f);
    }

    for (auto& s : strands)
        if (! s->isIdle()) s->advance();
}

bool Deck::isPlaying() const                            { return taken ? motion.isMoving() : mainStrand() != nullptr; }

void Deck::describe (DeckState& state) const
{
    state = {};
    state.isTaken = taken;
    state.keyLock = keyLock;
    const auto* const strand = mainStrand();
    if (strand != nullptr) state.isStarved = strand->isStarved();

    if (taken)
    {
        state.track = track;
        state.isLoaded = sound.asset != nullptr;
        if (! state.isLoaded) return;

        const bool hasGrid = grid->isValid();
        state.sourceSeconds = motion.source() / tools.sampleRate;
        state.beat = hasGrid ? motion.beat() : 0;
        state.rate = motion.isMoving() ? motion.rate() : 0;
        state.loopStart = motion.loop().startBeat;
        state.loopBeats = motion.loop().isOn ? motion.loop().beats : 0;
        state.slip = slip;
        state.slipBeat = slip && hasGrid ? shadow.beat() : state.beat;
        state.phaseOffset = motion.phaseOffset();
        state.isPlaying = motion.mode() == Motion::Mode::playing;
        state.isScratching = motion.mode() == Motion::Mode::scratching;
        state.followsTempo = motion.followsTempo();
        state.locksPhase = motion.locksPhase();
        return;
    }

    if (strand == nullptr) return;
    const auto& course = strand->plannedCourse();
    const auto& segment = course.segment();
    const double tape = course.tapeAt (0);

    state.segment = segment.id;
    state.track = segment.track;
    state.isLoaded = state.isPlaying = state.followsTempo = state.locksPhase = true;
    state.sourceSeconds = (tape + (double) course.pieceAt ((Frame) std::floor (tape)).offset) / tools.sampleRate;
    state.beat = state.slipBeat = segment.grid.isValid() ? segment.grid.beatAt (state.sourceSeconds) : 0;
    state.rate = (course.tapeAt (quantum) - tape) / quantum;
    state.keyLock = segment.pitch == Pitch::keyLocked;
}
}
