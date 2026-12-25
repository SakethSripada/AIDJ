#include "EventLog.h"
#include <algorithm>
#include <chrono>

namespace spritz::session
{
std::uint64_t EventLog::add (LogEntry::Kind kind, std::string who, std::string text)
{
    std::uint64_t number = 0;
    {
        const std::lock_guard lock (mutex);
        number = ++lastNumber;
        entries.push_back ({ number, clock(), kind, std::move (who), std::move (text) });
        if (entries.size() > most) entries.pop_front();
    }
    hasMore.notify_all();
    return number;
}

std::uint64_t EventLog::last() const
{
    const std::lock_guard lock (mutex);
    return lastNumber;
}

void EventLog::continueFrom (std::uint64_t number)
{
    const std::lock_guard lock (mutex);
    lastNumber = std::max (lastNumber, number);
}

void EventLog::close()
{
    { const std::lock_guard lock (mutex); isClosed = true; }
    hasMore.notify_all();
}

std::vector<LogEntry> EventLog::after (std::uint64_t number, double maxSeconds, const std::function<bool (const LogEntry&)>& wanted,
                                       const std::function<bool()>& keepWaiting) const
{
    using namespace std::chrono;
    constexpr auto patience = milliseconds (100);               // between two looks at keepWaiting
    const auto end = steady_clock::now() + duration_cast<steady_clock::duration> (duration<double> (std::clamp (maxSeconds, 0.0, 86400.0)));

    std::unique_lock lock (mutex);
    auto seen = number;

    for (;;)
    {
        const auto from = std::upper_bound (entries.begin(), entries.end(), seen, [] (std::uint64_t n, auto& e) { return n < e.number; });
        const bool isThere = std::any_of (from, entries.end(), [&] (auto& e) { return ! wanted || wanted (e); });
        seen = std::max (seen, lastNumber);

        if (isThere || isClosed || steady_clock::now() >= end) break;
        hasMore.wait_until (lock, std::min (end, steady_clock::now() + patience));

        if (keepWaiting)
        {
            // It may ask something of the session, which may just want to write down an event.
            lock.unlock();
            const bool goOn = keepWaiting();
            lock.lock();
            if (! goOn) break;
        }
    }

    const auto from = std::upper_bound (entries.begin(), entries.end(), number, [] (std::uint64_t n, auto& e) { return n < e.number; });
    return { from, entries.end() };
}
}
