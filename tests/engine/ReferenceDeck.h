#pragma once

#include "engine/Command.h"
#include <algorithm>
#include <cmath>
#include <optional>

namespace spritz::engine::test
{
/** The clock of a set without a plan: beats that pass at a tempo that glides. */
struct ReferenceClock
{
    double beat = 0, bpm = 120, targetBpm = 120, glideLeft = 0;

    double perFrame() const                             { return bpm / 60 / 44100; }

    void step()
    {
        if (glideLeft >= 1) { bpm += (targetBpm - bpm) / glideLeft; --glideLeft; }
        else                bpm = targetBpm;
        beat += perFrame();
    }
};

/** What a deck should do, written down from the descriptions in Command.h and nothing else, in the simplest
    way there is: one frame after the other. It knows only tracks with a steady tempo. */
class ReferenceDeck
{
public:
    enum class Mode { stopped, playing, braking, scratching };

    struct Glide
    {
        double value = 0, target = 0, left = 0;
        void to (double wanted, double seconds)         { target = wanted; left = std::floor (seconds * 44100); if (left < 1) value = wanted; }
        void step()                                     { if (left >= 1) { value += (target - value) / left; --left; } else value = target; }
    };

    struct Playhead
    {
        Mode mode = Mode::stopped;
        double beat = 0, travelled = 0;                 // of the track; what it moved by itself, jumps aside
        bool follows = false, locks = false, playsAfterScratch = false;
        double ratio = 1, ownRate = 1, offset = 0, nudgeLeft = 0;
        Glide speed { 1, 1, 0 }, bend;
        bool loopIsOn = false, isInLoop = false;
        double loopStart = 0, loopBeats = 0;
    };

    ReferenceDeck (double trackBpm, double trackBeats) : bpm (trackBpm), lastBeat (trackBeats) {}

    Playhead now;
    std::optional<Playhead> underneath;                 // with slip on

    bool isMoving() const                               { return now.mode != Mode::stopped; }

    void step (const ReferenceClock& clock)
    {
        step (now, clock);
        if (underneath) step (*underneath, clock);
    }

    void play (ReferenceClock& clock, bool isAlone)
    {
        if (underneath && ! isMoving() && underneath->mode != Mode::stopped) { now = *underneath; return; }

        auto& p = now;
        if (p.mode == Mode::scratching) p.playsAfterScratch = true;
        if (p.mode == Mode::playing || p.mode == Mode::scratching || p.beat >= lastBeat) return;
        const bool wasStill = p.mode == Mode::stopped;

        // The set has nothing else to go by.
        if (p.mode == Mode::stopped && isAlone && p.follows && p.locks) clock.beat = (p.beat - p.offset) / p.ratio;

        if (p.mode == Mode::braking && ! p.follows) p.speed.to (p.ownRate, 0.1);
        else                                        p.speed.to (p.ownRate, 0);
        p.mode = Mode::playing;
        if (p.follows && p.locks) p.beat = inPhase (p, p.beat, clock);
        if (underneath && wasStill) *underneath = p;
    }

    void stop (double brakeSeconds, const ReferenceClock& clock)
    {
        auto& p = now;
        p.playsAfterScratch = false;
        if (p.mode == Mode::stopped || p.mode == Mode::scratching) return;
        if (brakeSeconds == 0) { p.mode = Mode::stopped; return; }
        // From the speed of the moment, with what a nudge adds to it.
        const double nudged = p.mode != Mode::playing || p.nudgeLeft == 0 ? 0 : std::copysign (0.08, p.nudgeLeft);
        p.speed.to (rateOf (p, clock) + nudged * (p.follows ? clock.perFrame() * p.ratio / beatsPerFrame() : 1), 0);
        p.speed.to (0, brakeSeconds);
        p.mode = Mode::braking;
    }

    /** `sinceThen` is how far it has played since the button was pressed. */
    void jump (double toBeat, double keepPhaseOf, double meantAtBeat, double sinceThen, const ReferenceClock& clock)
    {
        auto& p = now;
        double landing = toBeat;
        if (keepPhaseOf > 0 && p.mode == Mode::playing) landing += nearest (meantAtBeat - toBeat, keepPhaseOf) + sinceThen;
        if (keepPhaseOf > 0 && p.mode == Mode::playing && p.loopIsOn && p.follows && p.locks) landing = inPhase (p, landing, clock);
        if (landing >= lastBeat) return;

        if (p.loopIsOn)
        {
            if (toBeat >= p.loopStart && toBeat < p.loopStart + p.loopBeats) landing = p.loopStart + positive (landing - p.loopStart, p.loopBeats);
            else                                                             p.loopIsOn = false;
        }

        land (p, landing);
        if (p.mode == Mode::playing && p.follows && std::abs (landing - inPhase (p, landing, clock)) > 0.002) p.locks = false;
    }

    void jumpBy (double beats)
    {
        auto& p = now;
        if (p.beat + beats < -32 || (p.loopIsOn ? p.loopStart + p.loopBeats + beats > lastBeat : p.beat + beats >= lastBeat)) return;
        p.loopStart += beats;
        land (p, p.beat + beats);
    }

    void setLoop (bool on, double start, double beats, const ReferenceClock& clock)
    {
        if (on) { loopIn (now, start, beats, clock); return; }
        if (underneath && now.loopIsOn && ! underneath->loopIsOn) { returnTo (*underneath); return; }
        loopOut (now, clock);
        if (underneath) loopOut (*underneath, clock);
    }

    void setSlip (bool on, const ReferenceClock& clock)
    {
        if (on == underneath.has_value()) return;
        if (on) { underneath = now; release (*underneath, clock); return; }
        returnTo (*underneath);
        underneath.reset();
    }

    void scratch (double wanted, const ReferenceClock& clock)
    {
        auto& p = now;

        if (p.mode != Mode::scratching)
        {
            p.playsAfterScratch = p.mode == Mode::playing;
            p.speed.to (isMoving() ? rateOf (p, clock) : 0, 0);
            p.mode = Mode::scratching;
        }
        p.speed.to (wanted, 0.004);
    }

    void endScratch (const ReferenceClock& clock)
    {
        if (now.mode != Mode::scratching) return;
        if (underneath && underneath->mode != Mode::stopped) returnTo (*underneath);
        else                                                 release (now, clock);
    }

    /** Something that is meant for the track, whether it is heard or not. */
    template <typename Change> void onBoth (Change change)
    {
        change (now);
        if (underneath) change (*underneath);
    }

    void setSync (Playhead& p, bool follows, bool locks, double ratio, const ReferenceClock& clock) const
    {
        if (p.follows && ! follows) p.ownRate = clock.perFrame() * p.ratio / beatsPerFrame();
        if (p.follows && ! follows && p.mode == Mode::playing) p.speed.to (p.ownRate, 0);
        p.ratio = ratio;
        p.follows = follows;
        p.locks = locks;
        if (locks) p.offset = 0;
        if (follows && locks && p.mode == Mode::playing) p.beat = inPhase (p, p.beat, clock);
    }

    void setRate (Playhead& p, double wanted) const
    {
        p.ownRate = wanted;
        if (p.mode == Mode::playing && ! p.follows) p.speed.to (wanted, 0.01);
    }

    double beatsPerFrame() const                        { return bpm / 60 / 44100; }

    static double positive (double x, double size)      { return x - size * std::floor (x / size); }
    static double nearest (double x, double size)       { return x - size * std::floor (x / size + 0.5); }

private:
    double rateOf (const Playhead& p, const ReferenceClock& clock) const
    {
        const double steady = p.mode == Mode::playing && p.follows ? clock.perFrame() * p.ratio / beatsPerFrame() : p.speed.value;
        return p.mode == Mode::playing ? steady * (1 + p.bend.value) : steady;
    }

    static double inPhase (const Playhead& p, double beat, const ReferenceClock& clock)
    {
        return beat - nearest (beat - clock.beat * p.ratio - p.offset, std::min (1.0, p.ratio));
    }

    static void land (Playhead& p, double beat)
    {
        p.beat = beat;
        p.isInLoop = p.loopIsOn && beat >= p.loopStart - 1.0e-5;
    }

    static double nextInPhase (const Playhead& p, double beat, const ReferenceClock& clock)
    {
        if (p.mode != Mode::playing || ! p.follows || ! p.locks) return beat;
        const double there = inPhase (p, beat, clock);
        return std::abs (there - beat) < 1.0e-4 ? beat : there > beat ? there : there + std::min (1.0, p.ratio);
    }

    void loopOut (Playhead& p, const ReferenceClock& clock) const
    {
        if (! p.loopIsOn) return;
        p.loopIsOn = false;
        if (const double next = nextInPhase (p, p.beat, clock); next < lastBeat) land (p, next);
    }

    void loopIn (Playhead& p, double start, double beats, const ReferenceClock& clock) const
    {
        if (beats <= 0 || beats / beatsPerFrame() < 150 || start + beats > lastBeat) return;
        const bool wasOn = p.loopIsOn;
        p.loopIsOn = true;
        p.loopStart = start;
        p.loopBeats = beats;
        if (p.beat >= start + beats || (wasOn && p.beat < start)) land (p, start + positive (p.beat - start, beats));
        else                                                      land (p, p.beat);
        if (wasOn && std::abs (nearest (beats, std::min (1.0, p.ratio))) < 1.0e-9) land (p, start + positive (nextInPhase (p, p.beat, clock) - start, beats));
    }

    void returnTo (const Playhead& p)
    {
        const bool isOver = p.mode == Mode::stopped && p.beat >= lastBeat;
        if (! isOver) now = p;
    }

    void release (Playhead& p, const ReferenceClock& clock) const
    {
        if (p.mode != Mode::scratching) return;
        const bool plays = p.playsAfterScratch && p.beat < lastBeat;
        p.mode = plays ? Mode::playing : Mode::stopped;
        p.speed.to (p.ownRate, 0);
        if (! plays) p.beat = std::clamp (p.beat, 0.0, lastBeat);
        if (! plays || ! p.follows || ! p.locks) return;

        // Not to before a loop that is heard.
        double landing = inPhase (p, p.beat, clock);
        if (p.loopIsOn && p.isInLoop) while (landing < p.loopStart) landing += p.loopBeats;
        land (p, landing);
    }

    void step (Playhead& p, const ReferenceClock& clock) const
    {
        if (p.mode == Mode::stopped) return;
        // While a speed glides, a frame is as long as its mean.
        double moved = rateOf (p, clock) / 2;
        double bent = p.bend.value / 2;
        p.speed.step();
        p.bend.step();
        bent += p.bend.value / 2;
        moved = (moved + rateOf (p, clock) / 2) * beatsPerFrame();
        if (p.mode == Mode::playing && p.follows) p.offset += bent * clock.perFrame() * p.ratio;

        if (p.mode == Mode::playing && p.nudgeLeft != 0)
        {
            const double most = 0.08 * (p.follows ? clock.perFrame() * p.ratio : beatsPerFrame());
            const double nudged = std::clamp (p.nudgeLeft, -most, most);
            p.nudgeLeft -= nudged;
            p.offset += nudged;
            moved += nudged;
        }

        p.beat += moved;
        p.travelled += moved;

        if (p.loopIsOn)
        {
            if (p.beat >= p.loopStart + p.loopBeats)            p.beat -= p.loopBeats;
            else if (p.isInLoop && p.beat < p.loopStart)        p.beat += p.loopBeats;
            else if (p.beat >= p.loopStart)                     p.isInLoop = true;
        }
        else if (p.mode == Mode::scratching)
        {
            // There is a little silence at both ends of a record, and no more.
            const double spare = 0.1 * bpm / 60;
            p.beat = std::clamp (p.beat, std::min (-spare, p.beat - moved), std::max (lastBeat + spare, p.beat - moved));
        }
        else if (const bool isBackward = ! (p.follows && p.mode == Mode::playing) && p.speed.value < 0; isBackward ? p.beat <= 0 : p.beat >= lastBeat)
        {
            p.beat = isBackward ? 0 : lastBeat;
            p.mode = Mode::stopped;
        }

        if (p.mode == Mode::braking && p.speed.left < 1 && p.speed.value == 0) p.mode = Mode::stopped;
    }

    double bpm, lastBeat;
};
}
