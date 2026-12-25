#pragma once

#include <string>
#include <vector>

namespace spritz::devices
{
/** What a person chose for the sound card. Empty names and zeros leave the choice to the program. */
struct CardSettings
{
    static constexpr int none = -1;

    std::string driver;                         // "CoreAudio", "ASIO"
    std::string output;                         // empty: the one that the system uses
    double rate = 0;
    int buffer = 0;

    // The first channel of each pair of outputs, from 0, or none.
    int master = 0, cue = 2, booth = none;

    bool split = false;                         // master left and headphones right on one pair, for a splitter cable

    std::string headphones;                     // a second card that carries the cue in place of a pair of the first
    int headphonesPair = 0;

    std::string mic;                            // the card with the microphone; empty: there is none
    int micChannel = 0;
    bool micIsStereo = false;

    bool operator== (const CardSettings&) const = default;

    std::string toText() const;                 // for the settings file
    static CardSettings fromText (const std::string&);
};

struct CardInfo { std::string driver, name; bool isUsual = false; };

/** What the open card offers. */
struct CardOptions
{
    std::vector<double> rates;
    std::vector<int> buffers;
    std::vector<std::string> outputs, inputs;   // names of channels
};

struct CardStatus
{
    enum class State
    {
        closed,                                 // none was opened, or it can't be
        running,
        lost,                                   // it was unplugged. Nothing plays until it is back or another is chosen
        waiting                                 // it is back after a long time and stays silent until resume()
    };

    State state = State::closed;
    std::string driver, name, problem;          // problem: for people, while it is closed or lost
    double rate = 0;
    int buffer = 0, outputs = 0;
    double latency = 0;                         // of the card and its driver, in seconds
    bool hasCue = false, hasBooth = false, hasMic = false, isSplit = false;

    std::string headphones, headphonesProblem;  // of the second card
    int overloads = 0;

    /** Too late for playing along, as with Bluetooth. */
    bool isLate() const                         { return state == State::running && latency > 0.1; }
    bool operator== (const CardStatus&) const = default;
};
}
