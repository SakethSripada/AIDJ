#pragma once

#include "Message.h"
#include <deque>
#include <map>

/** What lamps should show, and what the device has been told. Only differences go out, and no more of them than the
    device can take: a slow port that is sent too much holds up the lamps that matter, or stops for good. */
namespace spritz::midi
{
class Outbox
{
public:
    enum class Priority : unsigned char { button, meter };

    static constexpr double lampSeconds = 0.02;     // one lamp changes at most this often

    explicit Outbox (int messagesPerSecond) : rate (messagesPerSecond) {}

    void show (Address, int value, Priority);
    /** Goes before all lamps, in order. */
    void send (Bytes);

    /** The device has changed the lamp by itself, or may have. */
    void forget (Address);
    void forgetAll();
    void darken (int value);                        // everything that was ever lit

    std::vector<Bytes> take (double now);
    bool isEmpty() const;

private:
    struct Entry
    {
        int wanted = 0, sent = -1;
        double sentAt = -1;
        Priority priority {};
    };

    int rate;
    double budget = 0, filledAt = -1;
    std::map<Address, Entry> lamps;
    std::deque<Bytes> messages;
};
}
