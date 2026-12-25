#pragma once

#include "session/Session.h"
#include <atomic>
#include <condition_variable>
#include <deque>

namespace spritz::session
{
/** What has happened, numbered. The latest ten thousand are kept. Any thread. */
class EventLog
{
public:
    explicit EventLog (std::function<std::int64_t()> now) : clock (std::move (now)) {}

    std::uint64_t add (LogEntry::Kind, std::string who, std::string text);
    std::uint64_t last() const;

    /** See Session::events(). */
    std::vector<LogEntry> after (std::uint64_t number, double maxSeconds, const std::function<bool (const LogEntry&)>& wanted,
                                 const std::function<bool()>& keepWaiting) const;

    /** Numbers go on from here, so that nobody mistakes an event for one of an earlier run. */
    void continueFrom (std::uint64_t number);

    /** Lets everyone go who waits. */
    void close();

private:
    static constexpr std::size_t most = 10000;

    std::function<std::int64_t()> clock;
    mutable std::mutex mutex;
    mutable std::condition_variable hasMore;
    std::deque<LogEntry> entries;
    std::uint64_t lastNumber = 0;
    bool isClosed = false;
};
}
