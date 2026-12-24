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
namespace aidj::booth
{
enum class Button : std::uint8_t
{
    play, cue, sync, keyLock, slip, quantize,
    hotCue,                                     // argument: slot, from 0
    clearHotCue,
    loop,                                       // argument: 0 for the size that is set, otherwise see beatsOf()
    loopHalve, loopDouble, loopIn, loopOut, reloop,
    roll,                                       // argument as for loop; as long as it is held
    jumpBack, jumpForward,                      // argument: beats
    moveLoopBack, moveLoopForward,
    nudgeBack, nudgeForward, bendDown, bendUp,
    keyDown, keyUp, keySync, keyReset,
    headphones, muteStem, soloStem,             // argument: stem
    killLow, killMid, killHigh,
    reverse, brake, spinback
};

std::string_view nameOf (Button);               // "hotCue", for mappings
std::optional<Button> findButton (std::string_view);

/** Sizes of loops, rolls and jumps are given as powers of two: 0 is one beat, 2 is four, -2 a quarter. */
constexpr double beatsOf (int power)            { return power >= 0 ? (double) (1 << power) : 1.0 / (1 << -power); }

/** Who moved something. A person always wins over an agent. */
enum class Hand : std::uint8_t { person, agent };

struct DeckStatus
{
    TrackRef track;
    bool isLoading = false;
    std::string problem;                        // why the last load failed, for people

    double cueSeconds = 0;
    int loopPower = 2;                          // the size that the loop button makes
    bool quantize = true, isPreviewing = false;
    float tempoRange = 0.08f;
    enum class Sync : std::uint8_t { off, tempo, beat } sync = Sync::beat;
    enum class Lamp : std::uint8_t { off, slow, fast, on } playLamp = Lamp::off, cueLamp = Lamp::off;

    /** Whether the deck plays what hands do and not the plan, and since when. */
    bool isTaken = false;
    Hand takenBy = Hand::person;
};

class Booth
{
public:
    /** Loads the sound of a track and calls back, from any thread. */
    using Loader = std::function<void (TrackRef, std::function<void (Result<AssetRef>)>)>;

    Booth (engine::Engine&, Loader);
    ~Booth();

    // Any thread but the audio thread ----------------------------------------------------------
    void press (int deck, Button, int argument = 0, Hand = Hand::person);
    void release (int deck, Button, int argument = 0, Hand = Hand::person);
    void releaseAll();                          // the window lost the keyboard, a controller was unplugged

    enum class LoadResult : std::uint8_t { started, deckIsPlaying, notFound };
    LoadResult load (int deck, TrackRef, bool evenIfPlaying = false);
    void eject (int deck);
    void copyDeck (int from, int to);           // instant doubles

    /** A knob or fader. It stays where the hand leaves it until letGo(). */
    void set (engine::ParamId, float value, Hand = Hand::person);
    void letGo (engine::ParamId);
    void letGoOfAll();
    /** The one knob that is a low-pass to the left and a high-pass to the right, -1 to 1. */
    void setFilter (int deck, float position, Hand = Hand::person);
    float filter (int deck) const;
    void setTempo (int deck, double rate);      // of the fader; moves the whole set if the deck follows it
    void setTempoRange (int deck, float range);

    void seek (int deck, double seconds);       // a click on the waveform; keeps the phase while playing in time
    void scratch (int deck, float rate);
    void endScratch (int deck);
    void takeDeck (int deck, Hand = Hand::person);
    void giveBack (int deck);

    DeckStatus status (int deck) const;

    /** Tracks changed by the deck's buttons, such as a new hot cue. */
    std::function<void (const Track&)> onTrackEdited;
    std::function<void (int deck)> onTaken;

    /** Call about 50 times a second, from one thread: finishes what takes time, updates lamps. */
    void tick();

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
