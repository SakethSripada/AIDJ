#include "Recorder.h"
#include <algorithm>
#include <chrono>
#include <filesystem>

namespace aidj::session
{
namespace
{
constexpr std::uintmax_t leastSpace = 1'000'000'000;
constexpr auto pause = std::chrono::milliseconds (50);
constexpr int pausesPerSecuring = 100;                  // five seconds: more isn't lost if the power goes
}

Recorder::Recorder (double rate) : sampleRate (rate), queue (std::make_unique<engine::SpscQueue<Block, capacity>>()) {}
Recorder::~Recorder()                                   { (void) stop(); }

Status Recorder::start (const std::string& file)
{
    if (thread.joinable()) return Error { "a recording is running already" };

    std::error_code problem;
    const std::filesystem::path path (std::u8string (file.begin(), file.end()));
    const auto space = std::filesystem::space (path.has_parent_path() ? path.parent_path() : std::filesystem::path ("."), problem);
    if (! problem && space.available < leastSpace) return Error { "less than 1 GB is free on the disk, which is too little for a recording" };

    auto made = SoundFileWriter::create (file, sampleRate);
    if (! made) return made.error();
    writer = std::move (*made);

    // What was left of an earlier recording. Nothing is pushed while isOn is false.
    for (Block old; queue->pop (old);) {}
    written = -1;
    dropped = 0;
    shouldStop = false;
    outcome = Ok {};
    isOn.store (true, std::memory_order_release);
    thread = std::thread ([this] { run(); });
    return Ok {};
}

Status Recorder::stop()
{
    if (! thread.joinable()) return Error { "nothing is being recorded" };
    isOn = false;
    shouldStop = true;
    thread.join();
    if (const auto s = writer->finish(); ! s && outcome) outcome = s;
    writer.reset();
    return outcome;
}

void Recorder::push (const float* left, const float* right) noexcept
{
    const auto number = pushed++;
    if (! isOn.load (std::memory_order_acquire)) return;

    Block block { number, {} };
    std::copy_n (left, engine::quantum, block.channels[0].begin());
    std::copy_n (right, engine::quantum, block.channels[1].begin());
    if (! queue->push (block)) dropped.fetch_add (engine::quantum, std::memory_order_relaxed);
}

bool Recorder::writeWaiting()
{
    static constexpr std::array<float, engine::quantum> silence {};

    for (Block block; queue->pop (block);)
    {
        // A gap in the numbers is sound that didn't fit into the queue.
        if (written < 0) written = block.number;
        for (; written < block.number; ++written)
            if (outcome) outcome = writer->write (silence.data(), silence.data(), engine::quantum);

        ++written;
        if (outcome) outcome = writer->write (block.channels[0].data(), block.channels[1].data(), engine::quantum);
    }

    return (bool) outcome;
}

void Recorder::run()
{
    for (int round = 1; ! shouldStop; ++round)
    {
        std::this_thread::sleep_for (pause);
        if (writeWaiting() && round % pausesPerSecuring == 0) outcome = writer->secure();

        // With a full disk there is nothing to wait for. stop() tells about it, and isRunning() at once.
        if (! outcome) { isOn = false; return; }
    }

    // The audio thread may have been in the middle of a push.
    std::this_thread::sleep_for (std::chrono::milliseconds (5));
    writeWaiting();
}
}
