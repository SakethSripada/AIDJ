#include "Fakes.h"
#include "midi/Controllers.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>

using namespace spritz;
using namespace spritz::midi;
using namespace spritz::midi::test;

TEST_CASE ("A message has become a command within a millisecond, also while lamps are worked out")
{
    FakeDesk desk;
    Controllers c (desk, "");
    c.connect ("a", "DDJ-400");
    c.connect ("b", "MC7000");

    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    const auto now = [start] { return std::chrono::duration<double> (Clock::now() - start).count(); };

    std::atomic<bool> isOver = false;
    std::thread other ([&]
    {
        while (! isOver)
        {
            c.tick (now());
            for (const auto* id : { "a", "b" }) c.output (id, now());
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }
    });

    std::vector<double> times;
    for (int i = 0; i < 2000; ++i)
    {
        const Bytes b { 0x90, 0x0b, (std::uint8_t) (i % 2 ? 0 : 127) };
        const auto before = now();
        c.receive ("a", b, before);
        times.push_back (now() - before);
        std::this_thread::sleep_for (std::chrono::microseconds (100));
    }
    isOver = true;
    other.join();

    // Not the very worst, which is when the system gives the time to another program.
    std::sort (times.begin(), times.end());
    INFO ("median " << times[1000] * 1e6 << " us, 99 % " << times[1980] * 1e6 << " us");
    CHECK (times[1980] < 0.001);
    CHECK (std::count (desk.log.begin(), desk.log.end(), "1 play") == 1000);
}

TEST_CASE ("Two of the same controller play four decks, and find them again")
{
    FakeDesk desk;
    Controllers c (desk, "");
    const auto play = [&] (const std::string& id) { desk.log.clear(); c.receive (id, Bytes { 0x90, 0x0b, 127 }, 1); return desk.take(); };

    c.connect ("first", "DDJ-400");
    c.connect ("second", "DDJ-400");
    CHECK (play ("first") == "1 play");
    CHECK (play ("second") == "3 play");

    c.disconnect ("first");
    c.connect ("first", "DDJ-400");
    CHECK (play ("first") == "1 play");
    CHECK (play ("nobody").empty());
}
