#pragma once

#include "booth/Booth.h"
#include "booth/EngineLink.h"
#include <vector>

namespace spritz::booth
{
class Deck;
class Knobs;

/** What the decks share. All of it is behind the lock of the booth. */
struct Desk
{
    Desk (engine::Engine&, const TrackSource*);
    ~Desk();

    EngineLink link;
    Settings settings;
    const TrackSource* tracks;
    std::vector<std::unique_ptr<Deck>> decks;
    std::unique_ptr<Knobs> knobs;

    /** Calls to the outside, which are made when the lock has been let go. */
    std::vector<std::function<void()>> afterwards;
    std::function<void (int deck)> announceTaken;
    std::function<void (const TrackRef&)> announceEdit;
    std::function<double (int deck)> beatsUntilPlanned;
    std::optional<Hand> tempoHeldBy;
    double seconds = 0;                         // of a clock that goes on while no audio runs
};

/** What somebody presses, and what its release will do. */
struct Hold
{
    enum class Release : std::uint8_t
    {
        nothing, endPreview, backFromSlip, play, endRoll, endBend, endReverse, setLoopIn, setLoopOut
    };

    Button button {};
    int argument = 0;
    Hand hand = Hand::person;
    int count = 0;
    Release release = Release::nothing;
    double start = 0, beats = 0;                // of a roll
};
}
