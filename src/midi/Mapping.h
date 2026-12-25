#pragma once

#include "Action.h"
#include "Message.h"
#include "Pickup.h"
#include "Values.h"
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

/** What the controls of one kind of controller do. Written as JSON, see docs/controllers.md; read once, and then
    this is all that a Controller looks at. */
namespace spritz::midi
{
/** Which deck a control is for. */
struct Place
{
    enum class Kind : unsigned char { none, fixed, side };

    Kind kind = Kind::none;
    int index = 0;                              // of the deck, or 0 for the left side and 1 for the right

    bool operator== (const Place&) const = default;
};

enum class Reading : unsigned char { button, position, steps };

struct Lamp
{
    std::vector<Address> at;                    // more than one if the device keeps another set for SHIFT
    Action shows;
    int on = 127, off = 0;
    std::optional<int> set;                     // of a pad that has something on it but isn't playing it
    bool isColored = false;                     // takes the nearest of the mapping's colors
    int from = 0, to = 127;                     // of meters and rings
};

struct Control
{
    std::optional<Address> at, low;             // low: the second message of 14 bits
    std::optional<Address> shifted, shiftedLow; // what the same control sends while the device's own SHIFT is held
    Action action, shiftAction;                 // shiftAction: nothing if it does the same
    Place place;
    int mode = -1;                              // of the mapping's modes, or -1 for all
    Reading reading = Reading::button;
    Encoding encoding = Encoding::twosComplement;
    bool isInverted = false;
    std::optional<Takeover> takeover;
    std::optional<float> amount;                // the value of toggle and hold, or how far one step of an encoder goes
    int ticksPerTurn = 0;                       // of a wheel; 0 for the mapping's
    std::optional<Lamp> lamp;
};

struct Mapping
{
    std::string name;
    std::vector<std::string> ports;             // parts of the names that the device's ports have
    std::string source, tested;                 // where the numbers come from, and on what it was tried
    std::vector<std::string> notes;

    std::vector<Bytes> start, stop;             // sent when it is connected and before it is left
    Bytes keepAlive;
    double keepAliveSeconds = 0;
    int messagesPerSecond = 1000;
    int ticksPerTurn = 720;
    Takeover takeover = Takeover::pickup;

    std::vector<std::string> modes;             // of the pads; the first is on at the start
    std::vector<std::pair<std::uint32_t, int>> colors;      // 0xRRGGBB and the value that shows it
    int dark = 0;                               // lamps on exit
    std::vector<Control> controls;
};

/** The error says which control is wrong, and what would be right. */
Result<Mapping> readMapping (std::string_view json);
}
