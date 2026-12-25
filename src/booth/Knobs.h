#pragma once

#include "booth/Desk.h"
#include <array>
#include <optional>

namespace spritz::booth
{
/** Everything of the mixer that hands hold: faders and knobs, the switches that lie over them, the filter knob
    and the key. */
class Knobs
{
public:
    explicit Knobs (Desk& d) : desk (d) {}

    static bool has (Button);
    bool press (int deck, Button, int argument, Hand);
    void release (int deck, Button, int argument, Hand);
    void releaseAll();

    bool set (engine::ParamId, float value, Hand);
    void letGo (engine::ParamId, Hand);
    void letGoOfAll();
    /** What was held only because another track was put on a deck of the plan. */
    void letGoOfLoaded (int deck);

    bool setFilter (int deck, float position, Hand);
    float filter (int deck) const;

    /** What belongs to the track goes back to normal. The rest stays where it stands, whatever the plan wants. */
    void trackLoaded (int deck);
    void copyTrackSettings (int from, int to);

    bool letsThrough (int deck) const;
    /** Including what has been set but isn't in the snapshot yet. */
    float value (engine::ParamId) const;
    void describe (int deck, DeckStatus&) const;

private:
    static constexpr float inaudible = 0.01f;           // -40 dB
    static constexpr int numBands = 3, numSwitches = numStems + numBands;

    struct Slot
    {
        std::optional<Hand> owner;
        bool isLoaded = false;                          // held because of a track that hands put on the deck
        bool isSilenced = false;                        // by a switch, which leaves the value alone
        float value = 0;
        std::uint32_t sentAt = 0;
    };

    struct Channel
    {
        std::array<Slot, engine::numDeckParams> slots;
        std::array<bool, numSwitches> isOff {};         // mutes and kills
        std::array<bool, numStems> isSolo {};
        std::optional<Hand> switchedBy;
        std::optional<float> filter;
        bool keyIsSynced = false;
    };

    struct Pressed { int deck, argument; Button button; Hand hand; int count; double at; bool before; };

    Slot& slotOf (engine::ParamId p)                    { return p.isMaster() ? master[p.index] : channels[p.scope].slots[p.index]; }
    const Slot& slotOf (engine::ParamId p) const        { return p.isMaster() ? master[p.index] : channels[p.scope].slots[p.index]; }
    bool exists (engine::ParamId) const;
    static engine::ParamId switched (int deck, int number);
    static std::optional<int> switchOf (engine::ParamId);
    bool* switchOf (int deck, Button, int argument);

    bool mayMove (engine::ParamId, Hand);
    void send (engine::ParamId, float value);
    void release (engine::ParamId, float glideSeconds);
    void applySwitches (int deck);
    bool pressSwitch (int deck, Button, int argument, Hand);
    bool shiftKey (int deck, float semitones, Hand);
    bool syncKey (int deck, Hand);
    bool pressHeadphones (int deck, bool only, Hand);
    bool refuse (int deck, std::string why);

    Desk& desk;
    std::array<Channel, engine::maxDecks> channels;
    std::array<Slot, engine::numMasterParams> master;
    std::vector<Pressed> pressed;
};
}
