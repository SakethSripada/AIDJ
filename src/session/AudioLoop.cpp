#include "session/AudioLoop.h"
#include "session/audio/RateConverter.h"
#include "session/audio/Recorder.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>

namespace spritz::session
{
using engine::quantum;

struct AudioLoop::Impl
{
    explicit Impl (engine::Engine& e) : engine (e), recorder (e.config().sampleRate) {}

    void prepare (double rate, int frames)
    {
        deviceRate = rate;
        maxFrames = std::max (1, frames);
        const double engineRate = engine.config().sampleRate;
        const int most = (int) std::ceil (maxFrames * engineRate / deviceRate) + 2 * quantum;
        for (auto* bus : { &master, &cue, &booth }) bus->prepare (engineRate, deviceRate, most);

        // The microphone waits until a whole quantum of it has arrived.
        mic.prepare (deviceRate, engineRate, 2 * maxFrames + 4 * (int) std::ceil (quantum * deviceRate / engineRate));
        mic.put (nullptr, nullptr, (int) std::ceil (quantum * deviceRate / engineRate));
        latency.store (master.latency(), std::memory_order_relaxed);
    }

    void renderQuantum (bool hasMic)
    {
        engine::Output out;
        for (std::size_t c = 0; c < 2; ++c)
        {
            out.master[c] = blocks[0][c].data();
            out.cue[c] = blocks[1][c].data();
            out.booth[c] = blocks[2][c].data();
        }

        if (hasMic && mic.available() >= quantum)
        {
            mic.take (blocks[3][0].data(), blocks[3][1].data(), quantum);
            out.mic = { blocks[3][0].data(), blocks[3][1].data() };
        }

        engine.render (out);
        recorder.push (out.master[0], out.master[1]);
        master.put (out.master[0], out.master[1], quantum);
        cue.put (out.cue[0], out.cue[1], quantum);
        booth.put (out.booth[0], out.booth[1], quantum);
    }

    void processPart (const Buses& buses, int start, int frames)
    {
        const auto at = [start] (auto* p) { return p != nullptr ? p + start : nullptr; };
        const bool hasMic = buses.mic[0] != nullptr;
        if (hasMic) mic.put (at (buses.mic[0]), at (buses.mic[1] != nullptr ? buses.mic[1] : buses.mic[0]), frames);

        while (master.missingFor (frames) > 0) renderQuantum (hasMic);
        take (master, at (buses.master[0]), at (buses.master[1]), frames);
        take (cue, at (buses.cue[0]), at (buses.cue[1]), frames);
        take (booth, at (buses.booth[0]), at (buses.booth[1]), frames);
    }

    /** With one channel there, it gets both. */
    void take (RateConverter& bus, float* left, float* right, int frames)
    {
        if ((left == nullptr) == (right == nullptr)) { bus.take (left, right, frames); return; }

        float* const only = left != nullptr ? left : right;
        std::array<float, 256> other;

        for (int done = 0; done < frames;)
        {
            const int n = std::min ((int) other.size(), frames - done);
            bus.take (only + done, other.data(), n);
            for (int i = 0; i < n; ++i) only[done + i] = 0.5f * (only[done + i] + other[(std::size_t) i]);
            done += n;
        }
    }

    engine::Engine& engine;
    Recorder recorder;
    double deviceRate = 0;
    int maxFrames = 0;
    std::atomic<double> latency { 0 };
    RateConverter master, cue, booth, mic;
    std::array<std::array<std::array<float, quantum>, 2>, 4> blocks {};
};

AudioLoop::AudioLoop (engine::Engine& e) : impl (std::make_unique<Impl> (e))    { prepare (e.config().sampleRate, 512); }
AudioLoop::~AudioLoop() = default;

void AudioLoop::prepare (double deviceRate, int maxFrames)      { impl->prepare (deviceRate, maxFrames); }

void AudioLoop::process (const Buses& buses, int frames, std::uint64_t hostTimeNs) noexcept
{
    using Clock = std::chrono::steady_clock;
    const auto began = Clock::now();

    for (int done = 0; done < frames;)
    {
        const int part = std::min (impl->maxFrames, frames - done);
        impl->processPart (buses, done, part);
        done += part;
    }

    // The engine is up to a quantum ahead of what the device got. Said for its position, the time runs evenly.
    const double ahead = impl->master.waiting() / impl->engine.config().sampleRate;
    const std::chrono::duration<double> taken = Clock::now() - began;
    const double given = std::max (1, frames) / impl->deviceRate;
    impl->engine.publishSnapshot (hostTimeNs == 0 ? 0 : hostTimeNs + (std::uint64_t) std::max (0.0, ahead * 1.0e9), (float) (taken.count() / given));
}

double AudioLoop::latencyFrames() const                         { return impl->latency.load (std::memory_order_relaxed); }

Status AudioLoop::startRecording (const std::string& file)      { return impl->recorder.start (file); }
Status AudioLoop::stopRecording()                               { return impl->recorder.stop(); }
bool AudioLoop::isRecording() const                             { return impl->recorder.isRunning(); }
std::int64_t AudioLoop::droppedFrames() const                   { return impl->recorder.droppedFrames(); }
}
