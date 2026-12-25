#pragma once

#include <optional>
#include <string_view>

/** From the numbers that controls send to positions and steps. */
namespace spritz::midi
{
/** Where a knob or fader stands, 0 to 1. With a middle, the value that means the middle gives exactly 0.5, though
    there is no whole number halfway between 0 and 127. The last percent at each end counts as the end, because worn
    faders don't get there. */
float positionOf (int value, int most, bool hasMiddle);

/** How a knob without ends says how far it was turned. Makers never agreed on one way. */
enum class Encoding : unsigned char
{
    twosComplement,                             // 1 is one step to the right, 127 one to the left
    offset64,                                   // 65 and 63
    signBit,                                    // 1 and 65
    onesComplement,                             // 1 and 126
    onOff                                       // 127 and 0, always a single step
};

int stepsOf (int value, Encoding);
std::string_view nameOf (Encoding);
std::optional<Encoding> findEncoding (std::string_view);

/** A control of 14 bits sends two messages, and between them its value is wrong by up to a 128th of the way. This
    waits for the second one, whichever that is, but not for one that isn't coming. */
class HighAndLow
{
public:
    static constexpr double patience = 0.003;   // seconds

    std::optional<int> high (int value, double now)     { return hear (value, Part::high, now); }
    std::optional<int> low (int value, double now)      { return hear (value, Part::low, now); }
    std::optional<int> tick (double now);
    bool isWaiting() const                              { return waitsFor != Part::none; }

private:
    enum class Part : unsigned char { none, high, low };

    std::optional<int> hear (int value, Part, double now);
    int whole() const                                   { return upper * 128 + lower; }

    int upper = 0, lower = 0;
    Part waitsFor = Part::none, comesFirst = Part::none;
    double since = 0, last = -1;
    bool isFirstPair = false;
};
}
