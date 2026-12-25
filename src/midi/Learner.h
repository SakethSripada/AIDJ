#pragma once

#include "Action.h"
#include "Mapping.h"
#include <map>
#include <optional>
#include <string>

/** Finds out what kind of control somebody is moving, from its messages alone. Listens until it is sure enough:
    a button needs a press and a release, a knob a turn. Knobs without ends have to be turned to the right first,
    because nothing else tells which of the two directions a device calls forward. */
namespace spritz::midi
{
struct Learned
{
    enum class Kind : unsigned char { button, knob, encoder, wheel };

    Kind kind = Kind::button;
    Address at;
    std::optional<Address> low;                 // the second message of 14 bits
    std::optional<Address> touch;               // of a wheel
    Encoding encoding = Encoding::twosComplement;
    bool isInverted = false;
    bool isCertain = true;                      // false if turning it to the left as well would tell more
};

class Learner
{
public:
    void hear (const Message&, double now);
    /** Nothing until the control has been moved enough and then been left alone for a moment. */
    std::optional<Learned> result (double now) const;
    void reset()                                { *this = {}; }

private:
    struct Heard
    {
        std::vector<int> values;                // the first few hundred
        double first = 0, last = 0;
    };

    std::map<Address, Heard> heard;
    double last = -1;
};

/** The control as an entry for a mapping, or why this control can't do that. `deck` is as in a mapping: "left", "2",
    or nothing. */
Result<std::string> controlFor (const Learned&, const Action&, const std::string& deck);

/** What a control of this kind is most likely meant for, when nothing was chosen. */
Action likelyAction (const Learned&);
}
