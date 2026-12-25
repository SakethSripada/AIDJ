#include "engine/deck/Motion.h"
#include <algorithm>

namespace spritz::engine
{
namespace
{
/** A nudge moves the track by speeding it up or slowing it down this much. */
constexpr double nudgeSpeed = 0.08;
constexpr double bendGlideSeconds = 0.05, rateGlideSeconds = 0.01, scratchGlideSeconds = 0.004, spinUpSeconds = 0.1;
constexpr double shortestLoopFrames = 150;

/** The silence at both ends of a record that a hand can turn it into. */
constexpr double leadSeconds = 0.1;

double wrap (double value, double size)                 { return value - size * std::floor (value / size + 0.5); }
}

Motion::Motion (const SetTime& t, const BeatGrid& g, double rate, Frame frames)
    : time (&t), grid (&g), sampleRate (rate), length ((double) frames)
{
}

double Motion::beatsPerFrame() const                    { return ratio * (time->beatAhead (quantum) - time->beatAhead (0)) / quantum; }

double Motion::driftIn (double frames) const
{
    const double perFrame = beatsPerFrame();
    const double nudged = std::min (std::abs (nudgeLeft), nudgeSpeed * perFrame * std::max (0.0, frames));
    return perFrame * bending.integral (frames) + std::copysign (nudged, nudgeLeft);
}

Motion::Place Motion::placeAt (double ahead) const noexcept
{
    Place p { position, 0, 0, 0 };
    const auto& l = activeLoop;

    if (isSynced())
    {
        p.beat = ratio * time->beatAhead (ahead) + phase;
        if (bending.isMoving() || bending.value != 0 || nudgeLeft != 0) p.beat += driftIn (ahead);

        if (l.isOn)
        {
            p.rounds = wrapped (std::floor ((p.beat - l.startBeat) / l.beats));
            p.beat -= p.rounds * l.beats;
        }

        p.source = framesAt (p.beat);
    }
    else if (currentMode != Mode::stopped)
    {
        p.source += speed.integral (ahead);

        if (currentMode == Mode::playing)
        {
            const double nudged = std::min (std::abs (nudgeLeft) * 60 * sampleRate / grid->bpmAt (grid->beatAt (position / sampleRate)),
                                            nudgeSpeed * std::max (0.0, ahead));
            const double meanSpeed = ahead > 0 ? speed.integral (ahead) / ahead : speed.value;
            p.source += meanSpeed * bending.integral (ahead) + std::copysign (nudged, nudgeLeft);
        }

        if (l.isOn)
        {
            p.rounds = wrapped (std::floor ((p.source - l.start) / l.length));
            p.source -= p.rounds * l.length;
        }
    }

    p.tape = p.source + tapeOffset + (l.isOn ? (round + p.rounds) * l.length : 0.0);
    return p;
}

Piece Motion::pieceAt (Frame tape) const noexcept
{
    const auto& l = activeLoop;
    if (! l.isOn) return { roundedFrames (-tapeOffset) };

    // Each round is placed by its number, so that it stays where it is however often it is asked for.
    const auto endOf = [&] (double r) { return (Frame) std::ceil (tapeOffset + l.start + (r + 1) * l.length); };
    const auto offsetOf = [&] (double r) { return roundedFrames (-(tapeOffset + r * l.length)); };
    const double lowest = l.isInside ? -1.0e9 : 0.0;

    double r = std::max (lowest, std::floor (((double) tape - tapeOffset - l.start) / l.length));
    if (tape >= endOf (r))                              ++r;
    else if (r > lowest && tape < endOf (r - 1))        --r;

    return { offsetOf (r), endOf (r), offsetOf (r + 1), (int) std::min (220.0, l.length / 2) };
}

void Motion::advance() noexcept
{
    ended = false;
    if (currentMode == Mode::stopped) return;

    const auto next = placeAt (quantum);

    if (isSynced())
    {
        const double drift = driftIn (quantum);
        phase += drift - next.rounds * activeLoop.beats;
        offset += drift;

        const double most = nudgeSpeed * beatsPerFrame() * quantum;
        nudgeLeft -= std::clamp (nudgeLeft, -most, most);
    }
    else if (currentMode == Mode::playing && nudgeLeft != 0)
    {
        const double most = nudgeSpeed * quantum * grid->bpmAt (grid->beatAt (position / sampleRate)) / (60 * sampleRate);
        const double moved = std::clamp (nudgeLeft, -most, most);
        nudgeLeft -= moved;
        offset += moved;
    }

    const double before = position;
    position = next.source;
    round += next.rounds;

    if (currentMode == Mode::scratching && ! activeLoop.isOn)
    {
        const double lead = leadSeconds * sampleRate;
        position = std::clamp (position, std::min (-lead, before), std::max (length + lead, before));
    }

    speed.advance (quantum);
    bending.advance (quantum);

    if (activeLoop.isOn && position >= activeLoop.start - 0.5) activeLoop.isInside = true;

    if (currentMode == Mode::braking && ! speed.isMoving())
        currentMode = Mode::stopped;

    const bool isBackward = ! isSynced() && speed.value < 0;

    if ((currentMode == Mode::playing || currentMode == Mode::braking) && ! activeLoop.isOn && (isBackward ? position <= 0 : position >= length))
    {
        moveTo (isBackward ? 0 : length);
        currentMode = Mode::stopped;
        ended = true;
    }
}

void Motion::moveTo (double source)
{
    position = source;
    tapeOffset = 0;
    round = 0;
    activeLoop.isInside = activeLoop.isOn && source >= activeLoop.start - 0.5;
}

void Motion::startSynced (double beat)                  { phase = beat - ratio * time->beatAhead (0); }

void Motion::moveToBeat (double beat)
{
    moveTo (framesAt (beat));
    if (isSynced()) startSynced (beat);
}

double Motion::beatInPhase (double beat) const
{
    // At half time, every second beat of the set falls between two of the track.
    const double step = std::min (1.0, ratio);
    const double inPhase = ratio * time->beatAhead (0) + offset;
    return beat - wrap (beat - inPhase, step);
}

/** A loop that is heard is not left for what comes before it. */
double Motion::stayingInside (double beat) const
{
    const double before = activeLoop.startBeat - beat;
    return activeLoop.isOn && activeLoop.isInside && before > 0 ? beat + activeLoop.beats * std::ceil (before / activeLoop.beats) : beat;
}

/** Loops of less than a beat lose the beats of the set. Going on over their end as often as it takes leads back. */
double Motion::nextInPhase (double beat) const
{
    if (! isSynced() || ! lock) return beat;
    const double inPhase = beatInPhase (beat);
    if (std::abs (inPhase - beat) < 1.0e-4) return beat;
    return inPhase > beat ? inPhase : inPhase + std::min (1.0, ratio);
}

void Motion::takeOver (double source, double tape, double beatsPerSetBeat, double rate, double loopLength, double loopEnd)
{
    position = source;
    tapeOffset = tape - source;
    ownRate = rate;
    speed.jumpTo (rate);
    currentMode = Mode::playing;

    if (grid->isValid())
    {
        // Plans follow the set. A ratio that is close to a simple one only differs by the unevenness of a grid.
        ratio = beatsPerSetBeat;
        for (const double simple : { 0.5, 1.0, 2.0 })
            if (std::abs (ratio / simple - 1) < 0.02) ratio = simple;

        const double now = grid->beatAt (source / sampleRate);
        follow = ratio > 0;
        startSynced (now);
        lock = std::abs (wrap (now - ratio * time->beatAhead (0), std::min (1.0, ratio))) < 0.05;
        offset = lock ? wrap (now - ratio * time->beatAhead (0), std::min (1.0, ratio)) : 0;
    }

    if (loopLength >= shortestLoopFrames)
    {
        const double start = loopEnd - loopLength;
        const double startBeat = grid->beatAt (start / sampleRate);
        activeLoop = { true, startBeat, grid->beatAt (loopEnd / sampleRate) - startBeat, start, loopLength, true };
    }
}

double Motion::playingRate() const
{
    if (! followsTempo()) return ownRate;
    const double beat = grid->beatAt (position / sampleRate);
    return beatsPerFrame() * 60 * sampleRate / grid->bpmAt (beat);
}

Motion::Effect Motion::play()
{
    if (currentMode == Mode::playing || currentMode == Mode::scratching)
    {
        wasPlaying = true;
        return Effect::none;
    }

    if (position >= length) return Effect::none;

    const bool spinsUp = currentMode == Mode::braking && ! locksPhase();
    currentMode = Mode::playing;

    if (spinsUp && ! followsTempo())
    {
        speed.glideTo (ownRate, spinUpSeconds * sampleRate);
        return Effect::none;
    }

    beginPlaying (grid->beatAt (position / sampleRate));
    return Effect::moved;
}

/** Playing goes on at a beat, or if it is locked at the closest one in phase. */
void Motion::beginPlaying (double beat)
{
    currentMode = Mode::playing;
    speed.jumpTo (ownRate);

    if (locksPhase())           moveToBeat (stayingInside (beatInPhase (beat)));
    else if (followsTempo())    moveToBeat (beat);
}

Motion::Effect Motion::stop (double brakeSeconds, double spinRate)
{
    wasPlaying = false;
    if (currentMode == Mode::stopped || currentMode == Mode::scratching) return Effect::none;

    if (brakeSeconds > 0)
    {
        speed.jumpTo (spinRate != 0 ? std::clamp (spinRate, -8.0, 8.0) : rate());
        speed.glideTo (0, brakeSeconds * sampleRate);
        currentMode = Mode::braking;
        return Effect::none;
    }

    position = source();
    currentMode = Mode::stopped;
    return Effect::moved;
}

Motion::Effect Motion::jump (double toBeat, double keepPhaseOf, double meantAtBeat)
{
    const auto isWithin = [this] (double beat) { return beat >= activeLoop.startBeat - 1.0e-9 && beat < activeLoop.startBeat + activeLoop.beats - 1.0e-9; };
    double landing = toBeat;

    if (keepPhaseOf > 0 && currentMode == Mode::playing)
    {
        // What the hand meant is judged by what was heard, and how far to go on by the time since then.
        double sinceThen = beat() - meantAtBeat;
        // What is heard is reckoned from clocks, and can seem to be a moment ahead.
        constexpr double slightlyAhead = 0.05;
        if (activeLoop.isOn && sinceThen < -slightlyAhead) sinceThen += activeLoop.beats;

        // Further than time can have passed: the deck jumped after the hand looked. Its phase still tells.
        constexpr double longestDelay = 2;
        if (sinceThen < -slightlyAhead || sinceThen > longestDelay) sinceThen -= keepPhaseOf * std::floor (sinceThen / keepPhaseOf);
        landing += wrap (meantAtBeat - toBeat, keepPhaseOf) + sinceThen;

        // A loop of less than a beat has a phase of its own. What the others play to is that of the set.
        if (activeLoop.isOn && locksPhase()) landing = beatInPhase (landing);
    }

    if (framesAt (landing) >= length) return Effect::none;

    if (activeLoop.isOn)
    {
        if (isWithin (toBeat))  landing -= activeLoop.beats * std::floor ((landing - activeLoop.startBeat) / activeLoop.beats);
        else                    activeLoop.isOn = false;
    }

    moveToBeat (landing);

    if (isSynced() && lock && std::abs (landing - beatInPhase (landing)) > 0.002)
        lock = false;

    return Effect::moved;
}

Motion::Effect Motion::jumpBy (double beats)
{
    const double landing = beat() + beats;
    const bool isLooping = activeLoop.isOn;
    const double end = isLooping ? activeLoop.startBeat + activeLoop.beats + beats : landing;

    if (framesAt (end) >= length + (isLooping ? 1 : 0) || landing < -32) return Effect::none;

    if (isLooping)
    {
        activeLoop.startBeat += beats;
        activeLoop.start = framesAt (activeLoop.startBeat);
        activeLoop.length = framesAt (end) - activeLoop.start;
    }

    moveToBeat (landing);
    return Effect::moved;
}

Motion::Effect Motion::setSync (bool wantsFollow, bool wantsLock, double wantedRatio)
{
    const double now = beat(), rateNow = playingRate();
    position = source();
    if (wantedRatio > 0) ratio = wantedRatio;

    if (! wantsFollow && followsTempo())
    {
        // The tempo stays as it is, and a deck that brakes goes on doing so.
        ownRate = rateNow;
        if (currentMode == Mode::playing) speed.jumpTo (rateNow);
    }

    // Asking for it again takes back what was nudged.
    if (wantsLock) offset = 0;
    follow = wantsFollow;
    lock = wantsLock;
    if (! isSynced()) return Effect::none;

    startSynced (now);
    if (! lock) return Effect::none;

    const double inPhase = beatInPhase (now);
    if (std::abs (inPhase - now) < 1.0e-4) { startSynced (inPhase); return Effect::none; }
    moveToBeat (stayingInside (inPhase));
    return Effect::moved;
}

Motion::Effect Motion::setLoop (bool on, double startBeat, double beats)
{
    const double now = beat();
    const bool wasOn = activeLoop.isOn;

    if (! on)
    {
        if (! wasOn) return Effect::none;
        const double here = source();
        tapeOffset += round * activeLoop.length;
        round = 0;
        position = here;
        activeLoop.isOn = activeLoop.isInside = false;

        const double next = nextInPhase (now);
        if (next == now || framesAt (next) >= length) return Effect::retaped;
        moveToBeat (next);
        return Effect::moved;
    }

    const double start = framesAt (startBeat), end = framesAt (startBeat + beats);
    if (! (beats > 0) || end - start < shortestLoopFrames || end > length + 1) return Effect::none;

    const double here = source();
    if (wasOn) tapeOffset += round * activeLoop.length;
    round = 0;
    position = here;

    activeLoop = { true, startBeat, beats, start, end - start, here >= start - 0.5 };
    const bool isPast = now >= startBeat + beats - 1.0e-9, isBefore = now < startBeat - 1.0e-9;
    const auto folded = [&] (double beat) { return beat - beats * std::floor ((beat - startBeat) / beats); };

    // Behind the end it comes back in, and a loop that is moved takes the playhead along, both in time.
    double landing = isPast || (isBefore && wasOn) ? folded (now) : now;

    if (wasOn && std::abs (wrap (beats, std::min (1.0, ratio))) < 1.0e-9)
        if (const double next = nextInPhase (landing); next != landing) landing = folded (next);

    if (landing == now) return Effect::retaped;
    moveToBeat (landing);
    return Effect::moved;
}

Motion::Effect Motion::scratch (double wanted)
{
    if (currentMode != Mode::scratching)
    {
        wasPlaying = currentMode == Mode::playing;
        const double before = isMoving() ? rate() : 0;
        const bool wasStill = ! isMoving();
        position = source();
        speed.jumpTo (before);
        currentMode = Mode::scratching;
        speed.glideTo (wanted, scratchGlideSeconds * sampleRate);
        return wasStill ? Effect::moved : Effect::none;
    }

    speed.glideTo (wanted, scratchGlideSeconds * sampleRate);
    return Effect::none;
}

Motion::Effect Motion::endScratch()
{
    if (currentMode != Mode::scratching) return Effect::none;

    if (! wasPlaying || position >= length)
    {
        currentMode = Mode::stopped;
        position = std::clamp (position, 0.0, length);
        return Effect::moved;
    }

    currentMode = Mode::playing;
    speed.jumpTo (ownRate);
    if (! followsTempo()) return Effect::none;

    const double now = grid->beatAt (position / sampleRate);

    if (! locksPhase())
    {
        startSynced (now);
        return Effect::none;
    }

    moveToBeat (stayingInside (beatInPhase (now)));
    return Effect::moved;
}

void Motion::setRate (double wanted)
{
    if (! std::isfinite (wanted)) return;
    ownRate = std::clamp (wanted, -4.0, 4.0);
    if (currentMode == Mode::playing && ! followsTempo()) speed.glideTo (ownRate, rateGlideSeconds * sampleRate);
}

void Motion::bend (double amount)                       { bending.glideTo (std::clamp (amount, -0.5, 0.5), bendGlideSeconds * sampleRate); }

void Motion::setBeatsMoved (double by)
{
    if (! isSynced()) return;
    phase -= ratio * by;
    if (std::abs (wrap (ratio * by, std::min (1.0, ratio))) > 0.002) lock = false;
}

bool Motion::isUnsteady() const
{
    // A window of the stretcher spans several rounds of such a loop and would smear them.
    constexpr double shortestStretchedSeconds = 0.06;
    return currentMode == Mode::braking || currentMode == Mode::scratching
        || (activeLoop.isOn && activeLoop.length < shortestStretchedSeconds * sampleRate);
}
}
