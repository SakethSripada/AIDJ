#include "Workers.h"
#include "Machine.h"

namespace spritz::session
{
Workers::Workers (int count, Urgency urgency)
{
    for (int i = 0; i < count; ++i) threads.emplace_back ([this, urgency] { run (urgency); });
}

Workers::~Workers()     { stop(); }

void Workers::post (std::function<void()> task)
{
    {
        const std::lock_guard lock (mutex);
        if (isStopping) return;
        waiting.push_back (std::move (task));
    }
    hasWork.notify_one();
}

void Workers::stop()
{
    std::deque<std::function<void()>> dropped;
    {
        const std::lock_guard lock (mutex);
        isStopping = true;
        dropped.swap (waiting);
    }
    hasWork.notify_all();
    for (auto& t : threads) if (t.joinable()) t.join();
}

bool Workers::runOne()
{
    if (! threads.empty()) return false;

    std::function<void()> task;
    {
        const std::lock_guard lock (mutex);
        if (waiting.empty()) return false;
        task = std::move (waiting.front());
        waiting.pop_front();
    }
    task();
    return true;
}

void Workers::run (Urgency urgency)
{
    if (urgency == Urgency::low) lowerPriority();

    for (;;)
    {
        std::function<void()> task;
        {
            std::unique_lock lock (mutex);
            hasWork.wait (lock, [this] { return isStopping || ! waiting.empty(); });
            if (isStopping) return;
            task = std::move (waiting.front());
            waiting.pop_front();
        }
        task();
    }
}
}
