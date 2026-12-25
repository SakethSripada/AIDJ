#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace spritz::session
{
/** Threads that do what they are given, in order. Without any threads, runOne() does the work, which lets
    tests go through hours in seconds with the same result every time. */
class Workers
{
public:
    enum class Urgency { normal, low };

    Workers (int threads, Urgency);
    ~Workers();

    void post (std::function<void()>);

    /** Drops what hasn't begun and waits for the rest. Nothing is taken on afterwards. */
    void stop();

    /** Does the next thing on this thread. False if there is nothing to do, or if there are threads for it. */
    bool runOne();
    bool hasThreads() const                     { return ! threads.empty(); }

private:
    std::mutex mutex;
    std::condition_variable hasWork;
    std::deque<std::function<void()>> waiting;
    std::vector<std::thread> threads;
    bool isStopping = false;

    void run (Urgency);
};
}
