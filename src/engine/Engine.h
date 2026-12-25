#pragma once

#include "engine/Command.h"
#include "engine/CompiledPlan.h"
#include "engine/Telemetry.h"
#include <memory>

namespace spritz::engine
{
struct Config
{
    double sampleRate = 44100;                  // fixed for a set; devices with another rate are resampled
    int decks = maxDecks;
    std::uint32_t seed = 1;
    bool isOffline = false;                     // no difference in sound, only in what is measured
};

/** What a taken deck plays. */
struct DeckMedia
{
    AssetRef asset;
    BeatGrid grid;
    std::uint64_t track = 0;
    float gain = 1;                             // matches the loudness of tracks
};

/** Stereo buses, each `quantum` frames long. Any may be null. */
struct Output
{
    std::array<float*, 2> master {}, cue {}, booth {};
    std::array<std::array<float*, 2>, maxDecks> decks {};       // after the fader, for measuring
    std::array<const float*, 2> mic {};                         // input
};

/** Plays a plan, and whatever hands do on top of it.

    Live playback, any size of device block and offline rendering all go through render(), so a
    preview sounds exactly like the performance. */
class Engine
{
public:
    explicit Engine (const Config& = {});       // allocates everything
    ~Engine();

    const Config& config() const;

    // Any thread that isn't the audio thread, one event for one reader ------------------------

    /** Replaces the plan from its validFrom on. If it arrives after that, the old one goes on and
        Event::planTooLate says so. */
    void publish (std::shared_ptr<const CompiledPlan>);

    /** Puts a track on a deck, which is taken by this and stops at beat 0 or the start. Empty media ejects. */
    void load (int deck, DeckMedia);
    /** Swaps the sound under a playing deck without a seam, such as when stems have become ready. */
    void replaceAsset (std::uint64_t track, AssetRef);
    void loadSample (int slot, AssetRef, double beats);         // beats: its length for playing in sync, or 0

    /** False if the queue is full, which means that audio isn't running. */
    bool send (const Command&);
    bool nextEvent (Event&);

    /** How far ahead of the playhead a new plan has to start, in frames. */
    Frame guard() const;

    /** Frees what the audio thread has finished with. Call it now and then. */
    void collect();

    // Any thread ----------------------------------------------------------------------------
    Snapshot snapshot() const;

    // The audio thread, or whoever renders offline ---------------------------------------------

    /** The next `quantum` frames. Never allocates, locks or waits. */
    void render (const Output&) noexcept;

    /** After a device block, with the time the device gave for it, to publish a Snapshot. */
    void publishSnapshot (std::uint64_t hostTimeNs, float load) noexcept;

    /** Before anything is rendered: where in the set to begin. A multiple of quantum. */
    void seek (Frame) noexcept;
    Frame position() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
}
