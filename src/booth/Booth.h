#pragma once

#include "base/Result.h"
#include "engine/Engine.h"
#include "music/Track.h"
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

/** What the buttons of a DJ deck do. The interface, the keyboard, controllers and an agent's live actions all
    press the same buttons here, so the rules of CUE, quantize, sync and loops exist once. They are written down
    in docs/decks.md and tested from one table. */
namespace spritz::booth
{
enum class Button : std::uint8_t
{
    play, cue,
    sync,                                       // argument: 0 on and off, 1 once without staying in sync, 2 the tempo only
    keyLock, slip, quantize,
    hotCue,                                     // argument: slot, from 0
    clearHotCue,
    loop,                                       // argument: 0 for the size that is set, otherwise see beatsOf()
    loopHalve, loopDouble, loopIn, loopOut, reloop,
    roll,                                       // argument as for loop; as long as it is held
    jumpBack, jumpForward,                      // argument: beats
    moveLoopBack, moveLoopForward,              // argument: beats
    nudgeBack, nudgeForward,                    // argument: milliseconds, 0 for 10
    bendDown, bendUp,                           // as long as they are held; argument: 0 for 4 %, 1 for 1 %
    keyDown, keyUp, keySync, keyReset,
    headphones,                                 // argument: 1 for this deck and no other
    muteStem, soloStem,                         // argument: stem
    killLow, killMid, killHigh,
    reverse,                                    // argument: 0 as long as it is held, 1 on and off
    brake, spinback                             // argument: milliseconds, 0 for the time in Settings
};

std::string_view nameOf (Button);               // "hotCue", for mappings
std::optional<Button> findButton (std::string_view);

/** Sizes of loops, rolls and jumps are given as powers of two: 0 is one beat, 2 is four, -2 a quarter. */
inline constexpr int oneBeat = 1000;             // as an argument of loop and roll, where 0 means the size that is set
constexpr double beatsOf (int power)            { return power >= 0 ? (double) (1 << power) : 1.0 / (1 << -power); }

/** Who moved something. A person always wins over an agent. */
enum class Hand : std::uint8_t { person, agent };

struct DeckStatus
{
    TrackRef track;
    bool isLoading = false;
    std::string problem;                        // why the last load failed, for people
    std::string notice;                         // why the last button did nothing, for people and agents

    double cueSeconds = 0;
    int loopPower = 2;                          // the size that the loop button makes
    bool quantize = true, isPreviewing = false;
    float tempoRange = 0.08f;
    enum class Sync : std::uint8_t { off, tempo, beat } sync = Sync::beat;
    enum class Lamp : std::uint8_t { off, slow, fast, on } playLamp = Lamp::off, cueLamp = Lamp::off;

    /** Whether the deck plays what hands do and not the plan, and since when. */
    bool isTaken = false;
    Hand takenBy = Hand::person;

    double tempo = 1;                           // at which it plays, or would play
    bool canQuantize = false;                   // false: the beats of the track aren't known well enough
    bool givesTempo = false;                    // the deck whose tempo the set has, as far as there is one
    double loopInSeconds = -1, loopOutSeconds = -1;         // the loop that reloop goes to; -1: not set
    bool repeatsItsEnd = false;                 // the track was over and nothing else played
    std::array<bool, numStems> isMuted {}, isSoloed {};
    std::array<bool, 3> isKilled {};            // low, mid, high
};

struct Settings
{
    enum class CueMode : std::uint8_t
    {
        standard,                               // CUE plays as long as it is held
        cuePlay                                 // CUE goes to the cue, and letting go of it plays
    };

    CueMode cueMode = CueMode::standard;
    double snapBeats = 1;                       // what quantize sets cues and loops to: 1/4, 1/2, 1 or 4
    bool startsAtFirstCue = true;               // where a track without a main cue is put when it is loaded
    bool goesOnAfterLoading = false;            // a deck that was loaded while it played plays the new track at once
    bool resetsMixerOnLoad = false;             // equalizer and filters
    bool repeatsTheEnd = true;                  // rather than silence, when the only track that plays is over
    float brakeSeconds = 1, spinbackSeconds = 1;
};

class Booth
{
public:
    /** Loads the sound of a track and calls back, from any thread. */
    using Loader = std::function<void (TrackRef, std::function<void (Result<AssetRef>)>)>;

    /** `tracks` tells which tracks the plan plays, so that their cues can be pressed too. */
    Booth (engine::Engine&, Loader, const TrackSource* tracks = nullptr);
    ~Booth();

    void setSettings (const Settings&);
    Settings settings() const;
    /** How long it takes from Snapshot::hostTimeNs until the end of that block is heard, and the clock that the host
        time comes from. A press is meant for what was heard. */
    void setLatency (double seconds, std::function<std::uint64_t()> clockNs = {});

    // Any thread but the audio thread ----------------------------------------------------------
    /** False if it did nothing, and then DeckStatus::notice says why. */
    bool press (int deck, Button, int argument = 0, Hand = Hand::person);
    void release (int deck, Button, int argument = 0, Hand = Hand::person);
    void releaseAll();                          // the window lost the keyboard, a controller was unplugged

    enum class LoadResult : std::uint8_t { started, deckIsPlaying, notFound };
    LoadResult load (int deck, TrackRef, bool evenIfPlaying = false, Hand = Hand::person);
    void eject (int deck, Hand = Hand::person); // on an empty deck, brings back the last track
    void copyDeck (int from, int to, Hand = Hand::person);  // instant doubles
    /** The track was analyzed or changed elsewhere. A deck that is playing gets a new grid once it stands still. */
    void updateTrack (const TrackRef&);
    /** Better sound of a track that is on a deck, such as its stems. Nothing is heard of the change. */
    void replaceSound (TrackId, AssetRef);
    void undoCueEdit (int deck);                // the last change of cues by the buttons

    /** A knob or fader. It stays where the hand leaves it until letGo(). */
    bool set (engine::ParamId, float value, Hand = Hand::person);
    void letGo (engine::ParamId, Hand = Hand::person);
    void letGoOfAll();                          // and of the tempo
    void letGoOfTempo();
    /** The one knob that is a low-pass to the left and a high-pass to the right, -1 to 1. */
    bool setFilter (int deck, float position, Hand = Hand::person);
    float filter (int deck) const;
    bool setTempo (int deck, double rate, Hand = Hand::person);     // of the fader; moves the whole set if the deck follows it
    void setTempoRange (int deck, float range);
    /** Shows this deck as the one that gives the tempo until it stops. The tempo itself doesn't change. */
    void giveTempo (int deck);

    bool seek (int deck, double seconds, Hand = Hand::person);      // a click on the waveform; keeps the phase while playing in time
    bool nudge (int deck, double beats, Hand = Hand::person);       // moves the track against the set, and it stays there
    bool setLoop (int deck, double startBeat, double beats, Hand = Hand::person);       // exactly this one
    void scratch (int deck, float rate);
    void endScratch (int deck);
    bool takeDeck (int deck, Hand = Hand::person);
    /** The deck goes to where the plan is by now. Without a plan it goes on, and agents may play it again. */
    void giveBack (int deck);

    DeckStatus status (int deck) const;

    /** Tracks changed by the deck's buttons, such as a new hot cue. */
    std::function<void (const Track&)> onTrackEdited;
    std::function<void (int deck)> onTaken;
    /** In how many beats the plan needs a deck. With less than 32 left, nothing is loaded to it by hand. */
    std::function<double (int deck)> beatsUntilPlanned;

    /** Call about 50 times a second, from one thread: finishes what takes time, updates lamps. */
    void tick();

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
