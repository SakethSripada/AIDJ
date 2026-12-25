#pragma once

#include "engine/Parameters.h"
#include "music/TempoMap.h"
#include <type_traits>
#include <variant>

/** What a hand, a controller or a live action does to the engine. Takes effect in the next quantum,
    or at the frame it is given. The rules of buttons, such as what CUE does when, are not here but in
    booth::, which turns them into these. */
namespace spritz::engine
{
inline constexpr Frame asSoonAsPossible = -1;

/** A hand holds a parameter: it has this value whatever the plan says, until ReleaseParam. */
struct SetParam     { ParamId id; float value; float glideSeconds; };
struct ReleaseParam { ParamId id; float glideSeconds; };

/** The deck leaves the plan and goes on exactly as it was, played by the commands below. */
struct TakeDeck     { std::uint8_t deck; };
/** Back to where the plan is by now. With nothing planned the deck stops. */
struct ReturnDeck   { std::uint8_t deck; float fadeSeconds; };

struct Play         { std::uint8_t deck; };
struct Stop
{
    std::uint8_t deck;
    float brakeSeconds;                         // 0: at once, with a fade of 3 ms
    float spinRate = 0;                         // other than 0: thrown to this speed first, such as -4 for a spinback
};

/** Moves the playhead, playing or not. */
struct Jump
{
    std::uint8_t deck;
    double toBeat;                              // of the track
    /** 0: exactly there. Otherwise it lands so far from there as the playhead is from a multiple of this
        many beats at `meantAtBeat`, plus what has passed since, so that a late press stays in time. */
    double keepPhaseOf;
    double meantAtBeat;                         // where the track was heard to be when the button was pressed
};
struct JumpBy       { std::uint8_t deck; double beats; };               // takes an active loop along

/** Follows the tempo of the set. With `lockPhase` its beats fall on the beats of the set. */
struct SetSync      { std::uint8_t deck; bool followTempo, lockPhase; float ratio; };   // ratio: 0.5, 1 or 2 beats of the track to one of the set
struct SetRate      { std::uint8_t deck; double rate; };                // of a deck that doesn't follow; 1 is the track's own tempo
struct Nudge        { std::uint8_t deck; float beats; };                // moves the phase and keeps it there
struct Bend         { std::uint8_t deck; float amount; };               // faster or slower while held: 0.04 is 4 %, 0 lets go
struct SetKeyLock   { std::uint8_t deck; bool on; };

/** A deck that is locked to the beats of the set is in phase again after a loop of less than a beat, and in a longer
    one that takes its place: it goes on to the next place that is. */
struct SetLoop      { std::uint8_t deck; double startBeat, beats; bool on; };
/** Plays on silently underneath. Switching it off goes to where the track would have been. */
struct SetSlip      { std::uint8_t deck; bool on; };

/** The platter is held or turned: the playhead moves at this rate, also backward, until the release. It
    can't be turned further than a tenth of a second beyond the ends of the track. */
struct Scratch      { std::uint8_t deck; float rate; };
struct EndScratch   { std::uint8_t deck; };

/** The tempo of the set, while no plan is running or a hand has taken it. */
struct SetTempo     { double bpm; float glideSeconds; };
struct ReleaseTempo {};

struct PlaySample   { std::uint8_t slot; float gain; bool loops, inSync; };
struct StopSample   { std::uint8_t slot; };

/** The beats and the tempo of the set become those of a taken deck. Everything goes on as it was; a deck whose
    beats no longer fall on those of the set isn't locked to it any more. Only while nothing of a plan is heard. */
struct AlignSet     { std::uint8_t deck; };
/** Instant doubles: a deck with the same track goes on where another one is in this very quantum, with its loop,
    tempo and sync. */
struct CopyDeck     { std::uint8_t deck, from; };

/** Holds the set: the clock stops and all sound fades within 20 ms. */
struct Pause        { bool on; };

struct Command
{
    using What = std::variant<SetParam, ReleaseParam, TakeDeck, ReturnDeck, Play, Stop, Jump, JumpBy, SetSync, SetRate, Nudge, Bend,
                              SetKeyLock, SetLoop, SetSlip, Scratch, EndScratch, SetTempo, ReleaseTempo, PlaySample, StopSample, Pause, AlignSet, CopyDeck>;

    What what;
    Frame at = asSoonAsPossible;
    std::uint32_t sequence = 0;                 // comes back in Event::commandApplied
};

static_assert (std::is_trivially_copyable_v<Command>);
}
