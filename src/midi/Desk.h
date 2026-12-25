#pragma once

#include "booth/Booth.h"
#include <array>
#include <cstdint>
#include <optional>

/** What a controller plays on. BoothDesk is the booth with the rest of the program; tests write down what is asked. */
namespace spritz::midi
{
inline constexpr int numHotCues = 8;

/** What lamps show and wheels need to know of a deck. */
struct DeckView
{
    using Lamp = booth::DeckStatus::Lamp;

    bool isLoaded = false, isPlaying = false, isTaken = false;
    bool sync = false, keyLock = false, slip = false, quantize = false;
    Lamp play = Lamp::off, cue = Lamp::off;
    double seconds = 0, length = 0, bpm = 0;    // bpm: of the track, 0 if it isn't known
    double loopBeats = 0;                       // 0: no loop is on
    float level = 0;                            // 0 to 1, as meters show it: 60 dB from end to end
    std::array<std::optional<std::uint32_t>, numHotCues> hotCues;       // colors, 0xRRGGBB
};

class Desk
{
public:
    virtual ~Desk() = default;

    virtual DeckView deck (int) const = 0;
    virtual float value (engine::ParamId) const = 0;

    virtual void press (int deck, booth::Button, int argument) = 0;
    virtual void release (int deck, booth::Button, int argument) = 0;

    virtual void set (engine::ParamId, float value) = 0;
    /** Stops whoever is moving it, where it is. Nothing if a hand has it already. */
    virtual void hold (engine::ParamId) = 0;
    virtual void letGo (engine::ParamId) = 0;

    virtual float filter (int deck) const = 0;                          // -1 to 1
    virtual void setFilter (int deck, float) = 0;
    virtual float tempo (int deck) const = 0;                           // of the fader, 0 slowest to 1 fastest
    virtual void setTempo (int deck, float) = 0;
    virtual void nextTempoRange (int deck) = 0;

    virtual void nudge (int deck, double beats) = 0;
    virtual void scratch (int deck, float rate) = 0;
    virtual void endScratch (int deck) = 0;
    virtual void seek (int deck, double seconds) = 0;

    virtual void load (int deck) = 0;                                   // what is selected in the library
    virtual void eject (int deck) = 0;
    virtual void giveBack (int deck) = 0;                               // to the plan
    virtual void browse (int rows) = 0;
    virtual void browseLists (int rows) = 0;                            // crates and playlists, on the left
    virtual void open() = 0;                                            // the selected list
    virtual void sample (int slot, bool isDown) = 0;
    virtual bool samplePlays (int slot) const = 0;
    virtual float masterLevel() const = 0;                              // as DeckView::level
};
}
