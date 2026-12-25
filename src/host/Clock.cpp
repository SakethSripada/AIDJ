#include "Clock.h"
#include <chrono>
#include <thread>

namespace spritz::host
{
namespace
{
constexpr int block = 512;
}

Clock::Clock (session::Session& s) : session (s)            { session.audio().prepare (session.engine().config().sampleRate, block); }

void Clock::run (const std::atomic<bool>& isOver, bool isFast, double seconds)
{
    using namespace std::chrono;
    const double rate = session.engine().config().sampleRate;
    const auto began = steady_clock::now();
    std::int64_t frames = 0;

    while (! isOver && (seconds <= 0 || (double) frames < seconds * rate))
    {
        const auto due = began + duration_cast<steady_clock::duration> (duration<double> ((double) frames / rate));
        if (! isFast) std::this_thread::sleep_until (due);

        session.audio().process ({}, block, (std::uint64_t) duration_cast<nanoseconds> (due.time_since_epoch()).count());
        frames += block;
        passed = (std::int64_t) ((double) frames / rate * 1000);

        // Without threads, the session does its part in between.
        if (! session.options().startsThreads && frames % (2 * block) == 0) session.step();
    }
}
}
