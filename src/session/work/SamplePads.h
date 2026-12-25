#pragma once

#include "engine/Engine.h"
#include "session/work/SampleBank.h"
#include "session/work/Workers.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>

namespace spritz::session
{
/** What lies on one pad of the sampler. */
struct SamplePad
{
    enum class Mode : std::uint8_t
    {
        once,                                   // to its end; another press starts it again
        loop,                                   // until it is pressed again
        hold                                    // for as long as it is held
    };

    std::string sound;                          // its name in the bank, or the path of a file. Empty: nothing
    std::string name;                           // for people
    double beats = 0;                           // its length when it plays in time with the set, or 0
    float gain = 1;
    Mode mode = Mode::once;
    bool isReady = false;                       // its sound is in memory
    std::string problem;                        // why it isn't, for people

    bool operator== (const SamplePad&) const = default;
};

/** The sixteen pads of the sampler: what lies on them, how they answer to a press, and that they are the same the
    next time. The window, controllers and agents all press them here. Any thread but the audio thread. */
class SamplePads
{
public:
    static constexpr int count = engine::numSampleSlots;
    using List = std::array<SamplePad, count>;

    /** Reads what lay on the pads from `file`, or takes the sounds that come with the program. */
    SamplePads (engine::Engine&, SampleBank&, Workers&, std::string file);

    List pads() const;
    /** Goes up with every change. */
    int version() const                         { return changes.load(); }

    /** Lays a sound on a pad. It is read in the background; isReady says when it can be played. */
    void put (int slot, SamplePad);
    void clear (int slot)                       { put (slot, {}); }
    /** The sounds that come with the program again, on every pad. */
    void reset();

    /** False if nothing is ready there. */
    bool press (int slot);
    void release (int slot);
    void stopAll();

private:
    engine::Engine& engine;
    SampleBank& bank;
    Workers& workers;
    const std::string file;

    mutable std::mutex mutex;
    List list;
    std::array<int, count> loads {};            // the newest load of each pad; what is older has been overtaken
    std::array<bool, count> isHeld {};
    std::atomic<int> changes { 1 };

    List usual() const;
    void load (int slot);                       // with the mutex held
    void read();
    void write() const;                         // with the mutex held
};
}
