#pragma once

#include "engine/deck/Replacements.h"
#include "engine/deck/Strand.h"
#include "engine/core/SpscQueue.h"

namespace spritz::engine
{
using EventQueue = SpscQueue<Event, 4096>;

/** One deck. It plays what the plan has for it until a hand takes it, and then what the commands say. */
class Deck
{
public:
    Deck (int index, DeckTools&, const Replacements&, EventQueue&);

    // All on the audio thread, between two quanta ----------------------------------------------
    void planArrived();                                 // the view has a next plan
    void planSwitched();                                // which has become the current one
    void setBeatsMoved (double by);
    void restart();                                     // silence, and then whatever is at the new place

    void load (ParcelRef);
    void replace (const ParcelRef&);
    /** Goes on where another deck is, which has the same track. */
    void playLike (const Deck&);

    void apply (const TakeDeck&)                        { take(); }
    void apply (const ReturnDeck&);
    void apply (const Play&);
    void apply (const Stop&);
    void apply (const Jump&);
    void apply (const JumpBy&);
    void apply (const SetSync&);
    void apply (const SetRate&);
    void apply (const Nudge&);
    void apply (const Bend&);
    void apply (const SetKeyLock& c)                    { keyLock = c.on; }
    void apply (const SetLoop&);
    void apply (const SetSlip&);
    void apply (const Scratch&);
    void apply (const EndScratch&);

    /** One quantum. `semitones` is the parameter, at the time that is being worked on. */
    void render (DeckSound&, float semitones) noexcept;
    void advance() noexcept;

    bool isTaken() const                                { return taken; }
    /** Of the hands, if the deck is taken. */
    const Motion& handMotion() const                    { return motion; }
    /** Slip: the track goes on without being heard, and with it the beats of the set. */
    bool goesOnUnheard() const                          { return slip && shadow.isMoving(); }
    /** Whether anything is playing here, silent faders aside. */
    bool isPlaying() const;
    void describe (DeckState&) const;

    /** How much earlier than it is heard a segment is looked for. */
    Frame lookAhead() const;

private:
    static constexpr std::size_t numStrands = 6;

    void take();
    /** How a segment of the plan moves right now, as hands would do it. */
    Motion motionOf (const Strand&) const;
    void followPlan();
    void findSegments (const ParcelRef& plan, double from, double until);
    void startSegment (const ParcelRef& plan, const Segment&, double heardFrom);
    Strand& freeStrand();
    Strand* planStrand() const;                         // the one that is heard
    const Strand* mainStrand() const                    { return taken ? live : planStrand(); }

    /** Makes the sound follow what the hands just did. `before` is how the deck moved until now. */
    void perform (Motion::Effect, const Motion& before);
    void startLiveStrand (float fadeInSeconds);
    void leaveLiveStrands (const Motion& before, float seconds, Fade::Shape = Fade::Shape::equalPower);
    void returnToShadow (const Motion& before);
    template <typename Change> void changeBoth (Change);
    float frames (float seconds) const                  { return seconds * (float) tools.sampleRate; }
    void report (Event::Kind, std::uint64_t a, std::uint64_t b = 0);

    const int index;
    DeckTools& tools;
    const Replacements& replacements;
    EventQueue& events;

    std::array<std::unique_ptr<Strand>, numStrands> strands;

    // While it follows the plan
    float returnFade = 0;                               // the next segment fades in over this, and the hands' sound out
    bool isReturning = false, isStarting = true;

    // While it is taken
    bool taken = false, keyLock = true, slip = false;
    Sound sound;
    BeatGrid noGrid;
    const BeatGrid* grid = &noGrid;
    std::uint64_t track = 0;
    float gain = 1;
    Motion motion, shadow;                              // with slip, the shadow is where it would have been
    Strand* live = nullptr;
};
}
