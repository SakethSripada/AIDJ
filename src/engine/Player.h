#pragma once

#include "engine/core/Seqlock.h"
#include "engine/deck/Deck.h"
#include "engine/time/Automation.h"
#include <deque>

namespace spritz::engine
{
/** Plays one-shot sounds. The mixer does, behind this. */
class SamplePlayer
{
public:
    virtual ~SamplePlayer() = default;
    virtual void play (int slot, const PcmAsset&, float gain, bool loops, double beats, bool inSync, Frame offset, Frame length, int delay) noexcept = 0;
    virtual void stop (int slot) noexcept = 0;
    virtual bool isPlaying (int slot) const noexcept = 0;
};

/** The engine without its mixer: plans, commands, decks and parameters. One quantum of it is what the
    mixer needs for one quantum. */
class Player
{
public:
    explicit Player (const Config&);
    ~Player();

    // One thread that isn't the audio thread ----------------------------------------------------
    void publish (std::shared_ptr<const CompiledPlan>);
    void load (int deck, DeckMedia);
    void replaceAsset (std::uint64_t track, AssetRef);
    void loadSample (int slot, AssetRef, double beats);
    bool send (const Command&);
    bool nextEvent (Event& e)                           { return events.pop (e); }
    Frame guard() const                                 { return shortestNotice + spareNotice; }
    void collect();

    // Audio thread -----------------------------------------------------------------------------
    /** Takes what has arrived since the last quantum. Works while nothing is rendered, too. */
    void receive (SamplePlayer*) noexcept;
    void render (std::array<DeckSound, maxDecks>&, ParamBlock&, MixerTime&, SamplePlayer*) noexcept;

    void seek (Frame) noexcept;
    Frame position() const noexcept                     { return (Frame) std::llround (time.now()); }
    bool isPaused() const noexcept                      { return paused; }
    void describe (Snapshot&) const noexcept;
    void report (Event::Kind kind, std::uint64_t a)     { events.push ({ kind, position(), a, 0 }); }

private:
    /** Something for the audio thread, in the order in which it was asked for. */
    struct Message
    {
        enum class Kind : std::uint8_t { command, load, replace, sample };
        Kind kind = Kind::command;
        int place = 0;                                  // deck or slot
        Command command { Pause { false } };
        Parcel* parcel = nullptr;
    };

    void post (Message);
    bool flush();
    void receivePlan();
    void handle (const Message&, SamplePlayer*);
    void execute (const Command&, SamplePlayer*);
    void applyWhenDue (const Command&, SamplePlayer*);
    void playPlannedHits (SamplePlayer&);
    void alignSetTo (int deck);
    void apply (const AlignSet&);
    void apply (const CopyDeck&);

    template <typename DeckCommand>
    void onDeck (const DeckCommand& c)                  { if (c.deck < decks.size()) decks[c.deck]->apply (c); }

    static constexpr int waitingPlaces = 256;

    // First, since everything else gives back to it.
    ParcelBin bin;
    std::atomic<Parcel*> arrivingPlan { nullptr };
    SpscQueue<Message, 2048> messages;
    std::deque<Message> overflow;                       // control thread: loads that didn't fit
    EventQueue events;

    const Config config;
    PlanView plans;
    SetTime time;
    Automation automation;
    StretcherPool stretchers;
    TapeReader reader;
    Workspace work;
    DeckTools tools;
    Replacements replacements;
    std::vector<std::unique_ptr<Deck>> decks;
    std::array<ParcelRef, numSampleSlots> samples;
    std::array<ParcelRef, Mixer::numSlots> playing;     // keeps what the sampler plays in memory

    Frame shortestNotice = 0, spareNotice = 0;
    std::array<Command, waitingPlaces> waiting;
    int numWaiting = 0;
    std::uint32_t lastCommand = 0;
    bool paused = false, hasStarted = false;
};
}
