#pragma once

#include "Desk.h"
#include "Mapping.h"
#include "Outbox.h"
#include "Wheel.h"
#include <array>
#include <functional>
#include <map>
#include <memory>

/** One device that is plugged in, with its mapping: turns its messages into what the desk does, and the state of the
    desk into its lamps. Knows no ports and no clock, so that tests can play it message by message. One thread at a
    time; Controllers sees to that. */
namespace spritz::midi
{
class Controller
{
public:
    /** `firstDecks` are what the left and the right side are for at the start. */
    Controller (std::shared_ptr<const Mapping>, Desk&, std::array<int, 2> firstDecks = { 0, 1 });
    ~Controller();

    void receive (const Message&, double now);
    void tick (double now);                         // every 2 ms while isBusy(), otherwise every 10
    bool isBusy() const;

    /** What has to go to the device now. */
    std::vector<Bytes> output (double now);
    bool isDrained() const                          { return outbox.isEmpty() && hasStopped == isFinished; }

    /** Everything that is held is let go, as if by hand. Values stay where they are. */
    void releaseAll();
    /** All lamps again, and nothing is known of the faders: the device was asleep or has restarted. */
    void refresh();
    /** Lets go, and puts all lamps out. */
    void finish();

    const Mapping& mapping() const                  { return *map; }
    int deckOf (int side) const                     { return sides[(std::size_t) side]; }

    /** Knobs that the value is waiting for, to be drawn next to those on the screen. Positions are 0 to 1. */
    struct Ghost { Action action; int deck = -1; float hand = 0, value = 0; };
    std::vector<Ghost> ghosts() const;

private:
    enum class Half : unsigned char { whole, low };
    struct Route { std::size_t control; Half half; bool isShifted; };
    struct Held { bool isDown = false; Action action; int deck = -1; };

    /** What changes about a control, next to the Control that says what it is. */
    struct Part
    {
        Held held;
        HighAndLow halves;
        bool isShifted = false;                     // through which address its last half came
        Pickup pickup, shiftPickup;
    };

    /** One effect at a time, chosen, switched and set by the buttons and the knob of an effect section. */
    struct Effects
    {
        engine::Fx which = engine::Fx::echo;
        bool isOn = false;
        float amount = 0.5f;
        std::array<bool, 4> decks {};
    };

    void press (std::size_t, bool isShifted, double now);
    void letGo (std::size_t, double now);
    void move (std::size_t, int value, int most, bool isShifted, double now);
    void turn (std::size_t, int steps, bool isShifted, double now);

    void begin (const Control&, const Action&, int deck, double now);
    void end (const Action&, int deck, double now);
    void step (const Control&, const Action&, int deck, int steps, double now);
    void setSide (int side, int deck);
    void setMode (int deck, const std::string&);

    float valueOf (const Action&, int deck) const;
    void setValue (const Action&, int deck, float position);
    void hold (const Action&, int deck);

    Effects& effectsOf (int deck)                   { return effects[(std::size_t) (deck + 1)]; }
    const Effects& effectsOf (int deck) const       { return effects[(std::size_t) (deck + 1)]; }
    std::array<bool, 4> decksOfEffects() const;
    bool isHeard (const Effects&) const;
    void changeEffect (int deck, const std::function<void (Effects&)>&);
    /** What a section without a deck chooses is also for the sections that have one. */
    void changeEffects (int deck, const std::function<void (Effects&)>&);
    void changeLength (int deck, float factor);

    int deckOf (const Place&) const;
    int modeOf (const Control&) const;
    bool isActive (const Control&) const;
    const Action& actionOf (const Control&, bool isShifted) const;
    Wheel& wheelOf (int deck)                       { return wheels[(std::size_t) deck]; }

    void showLamps (double now);
    int valueOf (const Lamp&, int deck, double now) const;
    int colorOf (std::uint32_t) const;
    void forgetLamp (const Control&);

    std::shared_ptr<const Mapping> map;
    Desk& desk;
    Outbox outbox;
    std::map<Address, std::vector<Route>> routes;
    std::vector<Part> parts;

    std::array<int, 2> sides;
    std::array<int, 4> modes {};                    // of each deck's pads
    std::array<bool, 4> vinyl { true, true, true, true };
    int shiftsDown = 0;
    std::array<Wheel, 4> wheels;
    std::array<Effects, 5> effects;                 // for sections without a deck, and for each deck
    mutable std::array<DeckView, 4> views;          // as of the last tick, for lamps
    double shownAt = -1, keptAliveAt = -1;
    bool isFinished = false, hasStopped = false;
};
}
