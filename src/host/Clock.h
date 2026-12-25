#pragma once

#include "session/Session.h"
#include <atomic>

namespace spritz::host
{
/** Stands in for a sound card: asks the session for sound at the pace of a card, or as fast as it comes. */
class Clock
{
public:
    explicit Clock (session::Session&);

    /** Until `isOver`, or so many seconds of music have passed if that is more than 0. */
    void run (const std::atomic<bool>& isOver, bool isFast, double seconds);

    /** Music time since the start, in milliseconds. */
    std::int64_t milliseconds() const           { return passed; }

private:
    session::Session& session;
    std::atomic<std::int64_t> passed { 0 };
};
}
