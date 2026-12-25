#include "booth/Deck.h"
#include <algorithm>
#include <cmath>

/** Loops and rolls. */
namespace spritz::booth
{
namespace
{
constexpr int smallestPower = -5, largestPower = 9;     // 1/32 of a beat to 512 beats
constexpr double shortestFrames = 150;
constexpr double nothingAt = 1.0e-6;                    // beats
}

std::optional<double> Deck::beatsFor (int argument) const
{
    if (argument == 0) return beatsOf (loopPower);
    if (argument == oneBeat) return 1.0;
    if (argument < smallestPower || argument > largestPower) return std::nullopt;
    return beatsOf (argument);
}

bool Deck::fits (double startBeat, double beats)
{
    const double start = secondsAt (startBeat), end = secondsAt (startBeat + beats), rate = desk.link.sampleRate();
    if (! (beats > 0) || (end - start) * rate < shortestFrames) return refuse ("That loop is too short");
    if (start < -1 / rate)          return refuse ("The loop would begin before the track");
    if (end > length() + 1 / rate)  return refuse ("The loop would end behind the track");
    return true;
}

/** Long loops begin at the closest beat, which may still be ahead, and short ones on their own grid. */
double Deck::loopStartFor (double beats) const
{
    const double beat = beatAt (heard());
    if (! canQuantize()) return beat;
    if (beats >= 1) return std::floor (beat + 0.5);
    const double before = std::floor (beat);
    return before + beats * std::floor ((beat - before) / beats + 0.5);
}

bool Deck::loopOn (double startBeat, double beats)
{
    return now.send (engine::SetLoop { (std::uint8_t) index, startBeat, beats, true }, [&] (DeckNow& n)
    {
        const double beat = beatAt (n.seconds);
        const bool isPast = beat >= startBeat + beats, isBefore = beat < startBeat;
        if (isPast || (isBefore && n.isLooping())) n.seconds = secondsAt (beat - beats * std::floor ((beat - startBeat) / beats));
        n.loopStart = startBeat;
        n.loopBeats = beats;
    });
}

void Deck::loopOff()
{
    if (! now->isLooping()) return;
    now.send (engine::SetLoop { (std::uint8_t) index, 0, 0, false }, [this] (DeckNow& n)
    {
        if (n.slip && loopUnderSlip == 0) n.seconds = n.slipSeconds;
        n.loopBeats = 0;
    });
    loopUnderSlip = 0;
}

bool Deck::setLoop (double startBeat, double beats, Hand hand)
{
    if (track == nullptr || ! std::isfinite (startBeat) || ! std::isfinite (beats) || ! fits (startBeat, beats) || ! take (hand)) return false;
    settle();
    loop = { true, true, startBeat, startBeat + beats };
    return loopOn (startBeat, beats);
}

//==============================================================================
bool Deck::pressLoop (int argument)
{
    if (isHeld (Hold::Release::endRoll))
    {
        // The roll stays as a loop. The track underneath is in step with it, so going there and into the loop
        // again leads to the same place.
        const double start = now->loopStart, beats = now->loopBeats;
        for (auto& h : holds)
            if (h.release == Hold::Release::endRoll) h.release = Hold::Release::nothing;
        now.send (engine::SetSlip { (std::uint8_t) index, false }, [] (DeckNow& n) { n.slip = false; });
        loop = { true, true, start, start + beats };
        const bool isOn = loopOn (start, beats);
        armSlip();
        return isOn;
    }

    const auto beats = beatsFor (argument);
    if (! beats) return refuse ("Loops go from 1/32 of a beat to 512 beats");

    if (now->isLooping() && std::abs (now->loopBeats - *beats) < nothingAt)
    {
        loopOff();
        return true;
    }

    const double start = now->isLooping() ? now->loopStart : quantizes() ? loopStartFor (*beats) : beatAt (heard());
    if (! fits (start, *beats)) return false;

    if (argument == oneBeat)    loopPower = 0;
    else if (argument != 0)     loopPower = argument;
    loop = { true, true, start, start + *beats };
    return loopOn (start, *beats);
}

bool Deck::resizeLoop (int by, Hand hand)
{
    const int power = loopPower + by;
    const double factor = by > 0 ? 2 : 0.5;

    if (track != nullptr && now->isLooping() && ! isHeld (Hold::Release::endRoll))
    {
        const double beats = now->loopBeats * factor;
        if (beats < beatsOf (smallestPower) || beats > beatsOf (largestPower) || ! fits (now->loopStart, beats)) return false;
        if (! take (hand)) return false;
        loop = { true, true, now->loopStart, now->loopStart + beats };
        loopPower = std::clamp (power, smallestPower, largestPower);
        return loopOn (loop.in, beats);
    }

    if (power < smallestPower || power > largestPower) return false;
    loopPower = power;

    if (track != nullptr && loop.hasIn && loop.hasOut)
    {
        const double beats = (loop.out - loop.in) * factor;
        if (secondsAt (loop.in + beats) <= length()) loop.out = loop.in + beats;
    }
    return true;
}

bool Deck::pressReloop()
{
    if (now->isLooping() && ! isHeld (Hold::Release::endRoll))
    {
        loopOff();
        return true;
    }

    settle();
    if (! loop.hasIn || ! loop.hasOut) return refuse ("There is no loop to go back to");
    const double beats = loop.out - loop.in;
    if (! fits (loop.in, beats)) return false;
    if (beatAt (heard()) >= loop.out && ! jumpAsQuantizeSays (secondsAt (loop.in))) return false;
    return loopOn (loop.in, beats);
}

//==============================================================================
bool Deck::pressLoopIn (Hold& hold)
{
    if (now->isLooping())
    {
        // As long as it is held the track runs on, and the start of the loop goes along.
        if (! take (hold.hand)) return false;
        settle();
        hold.release = Hold::Release::setLoopIn;
        loopOff();
        return true;
    }

    loop.in = beatAt (snapped (heard()));
    loop.hasIn = true;
    loop.hasOut = loop.hasOut && loop.out > loop.in;
    return true;
}

bool Deck::pressLoopOut (Hold& hold)
{
    if (! take (hold.hand)) return false;

    if (now->isLooping())
    {
        settle();
        hold.release = Hold::Release::setLoopOut;
        loopOff();
        return true;
    }

    if (! loop.hasIn) return refuse ("Set the start of the loop first");
    const double out = beatAt (snapped (heard()));
    if (out <= loop.in + nothingAt) return refuse ("The end of a loop comes after its start");
    if (! fits (loop.in, out - loop.in)) return false;
    loop.out = out;
    loop.hasOut = true;
    return loopOn (loop.in, out - loop.in);
}

void Deck::finishLoopIn()
{
    const double in = beatAt (snapped (heard()));
    loop.in = in;
    loop.hasOut = in < loop.out - nothingAt && fits (in, loop.out - in);
    if (loop.hasOut) loopOn (in, loop.out - in);
}

void Deck::finishLoopOut()
{
    loop.out = beatAt (snapped (heard()));
    loop.hasOut = loop.out > loop.in + nothingAt && fits (loop.in, loop.out - loop.in);
    if (loop.hasOut) loopOn (loop.in, loop.out - loop.in);
}

bool Deck::moveLoop (double beats, Hand hand)
{
    if (! loop.hasIn || ! loop.hasOut) return refuse ("There is no loop to move");
    const double size = loop.out - loop.in, start = loop.in + beats;
    if (! fits (start, size)) return false;

    if (now->isLooping() && ! isHeld (Hold::Release::endRoll))
    {
        if (! take (hand)) return false;
        loopOn (start, size);
    }

    loop.in = start;
    loop.out = start + size;
    return true;
}

//==============================================================================
bool Deck::pressRoll (Hold& hold)
{
    const auto beats = beatsFor (hold.argument);
    if (! beats) return refuse ("Rolls go from 1/32 of a beat to 512 beats");
    if (! now->isPlaying || previewing) return refuse ("A roll needs a track that plays");

    // From where the track would be by now, if another roll is held already.
    const bool isAnother = isHeld (Hold::Release::endRoll) && now->slipSeconds < length();
    if (isAnother) dropSlip();
    const double start = loopStartFor (*beats);
    startSlip();
    if (! fits (start, *beats))
    {
        endRoll();
        return false;
    }

    hold.start = start;
    hold.beats = *beats;
    hold.release = Hold::Release::endRoll;
    return loopOn (start, *beats);
}

void Deck::endRoll()
{
    // The one that was pressed last counts, which is the last in the list.
    const auto before = std::find_if (holds.rbegin(), holds.rend(), [] (const Hold& h) { return h.release == Hold::Release::endRoll; });

    if (before != holds.rend())
    {
        if (std::abs (now->loopStart - before->start) < nothingAt && std::abs (now->loopBeats - before->beats) < nothingAt) return;

        // By way of where the track would be, since the smaller loop has lost which part of the larger one it is.
        if (now->slipSeconds < length())
        {
            dropSlip();
            startSlip();
        }
        loopOn (before->start, before->beats);
        return;
    }

    // Behind the end of the track there is nowhere to go back to, and the roll would go on.
    const bool isOver = now->slipSeconds >= length();
    dropSlip();
    if (isOver) loopOff();
    armSlip();
}

/** A deck that is the last one to play goes on with the end of its track, since silence is worse. */
void Deck::repeatEnd()
{
    if (repeatsItsEnd && ! now->isLooping()) repeatsItsEnd = false;
    if (! desk.settings.repeatsTheEnd || ! ends.hasTail || ! now->isPlaying || previewing || now->isLooping() || desk.link.planIsRunning()) return;

    constexpr double tailBeats = 4, ahead = 0.25;       // seconds
    const double end = secondsAt (ends.tailBeat + tailBeats);
    if (now->seconds < end - ahead * std::max (1.0, now->rate) || now->seconds > end || ! isAudible()) return;

    const bool othersPlay = std::any_of (desk.decks.begin(), desk.decks.end(), [this] (auto& d) { return d.get() != this && d->isAudible(); });
    if (othersPlay || ! fits (ends.tailBeat, tailBeats) || ! loopOn (ends.tailBeat, tailBeats)) return;

    loop = { true, true, ends.tailBeat, ends.tailBeat + tailBeats };
    repeatsItsEnd = true;
    say ("The track is over and nothing else plays, so its end repeats");
}
}
