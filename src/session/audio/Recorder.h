#pragma once

#include "engine/CompiledPlan.h"
#include "engine/core/SpscQueue.h"
#include "session/audio/SoundFileWriter.h"
#include <atomic>
#include <filesystem>
#include <memory>
#include <thread>

namespace spritz::session
{
/** Takes sound from the audio thread and writes it to a file on a thread of its own. If the disk doesn't keep
    up for more than ten seconds, what is lost becomes silence in the file, so that everything after it stays
    where it was. */
class Recorder
{
public:
    explicit Recorder (double sampleRate);
    ~Recorder();

    Status start (const std::string& file);
    /** Tells whether all of it has been written. */
    Status stop();

    bool isRunning() const                              { return isOn.load (std::memory_order_acquire); }
    std::int64_t droppedFrames() const                  { return dropped.load (std::memory_order_relaxed); }

    /** The audio thread, with one quantum. */
    void push (const float* left, const float* right) noexcept;

private:
    struct Block
    {
        std::int64_t number;
        std::array<std::array<float, engine::quantum>, 2> channels;
    };

    static constexpr std::size_t capacity = 8192;       // blocks: almost 12 s at 44.1 kHz

    const double sampleRate;
    std::unique_ptr<engine::SpscQueue<Block, capacity>> queue;
    std::unique_ptr<SoundFileWriter> writer;
    std::filesystem::path folder;
    std::thread thread;
    std::atomic<bool> isOn { false }, shouldStop { false };
    std::atomic<std::int64_t> dropped { 0 };
    std::int64_t pushed = 0, written = 0;               // blocks; the one is the audio thread's, the other the writer's
    Status outcome = Ok {};

    void run();
    bool writeWaiting();
};
}
