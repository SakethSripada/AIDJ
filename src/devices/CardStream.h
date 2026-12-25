#pragma once

#include "devices/Clock.h"
#include "devices/ClockBridge.h"
#include "session/AudioLoop.h"
#include <juce_audio_devices/juce_audio_devices.h>

namespace spritz::devices
{
/** What plays through the card: session::AudioLoop in the program, and something simple in tests. */
class Player
{
public:
    virtual ~Player() = default;
    virtual void prepare (double rate, int maxFrames) = 0;
    virtual void process (const session::AudioLoop::Buses&, int frames, std::uint64_t heardAt) noexcept = 0;
};

/** The audio thread's side of the card. It gives each bus its channels, and it fades wherever sound begins or
    ends. While it is silent the player isn't called, so the music waits where it was. */
class CardStream final : public juce::AudioIODeviceCallback
{
public:
    explicit CardStream (Player& p) : player (p) {}

    /** Channels among those that are active, or -1. */
    struct Routing
    {
        std::array<int, 2> master { 0, 1 }, cue { -1, -1 }, booth { -1, -1 }, mic { -1, -1 };
        bool isSplit = false;                   // the pair of the master carries it on the left and the cue on the right
        double latency = 0;                     // seconds, for cards that don't say when a block is heard
    };
    void setRouting (const Routing& r)          { routing = r; }        // while it is stopped

    /** Lets the cue go to a second card as well. The bridge outlives this. Any time. */
    void setBridge (ClockBridge*);

    /** Waits until it is silent, for as long as that can take if the card still works. */
    void fadeOut();
    void resume();                              // fades in, also after a long interruption
    bool isWaiting() const                      { return state.load() == State::waits; }

    /** Grows with every block. */
    std::uint32_t blocks() const                { return numBlocks.load (std::memory_order_relaxed); }
    bool hasFailed() const                      { return failed.load(); }

    /** After an interruption longer than this it waits for resume(). A crowd that has been standing in silence
        for so long has moved on, and music from nowhere would frighten it. */
    static constexpr double longestGap = 10;

    // For tests: a clock that counts nanoseconds.
    std::uint64_t (*clock)() noexcept = nowWithSleep;

    void audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs, int frames,
                                           const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override;
    void audioDeviceStopped() override {}
    void audioDeviceError (const juce::String&) override        { failed = true; }

private:
    enum class State { plays, fades, silent, waits };

    Player& player;
    Routing routing;
    std::atomic<State> state { State::plays };
    std::atomic<bool> failed { false }, ignoresGap { true };
    std::atomic<std::uint32_t> numBlocks { 0 };

    juce::SpinLock bridgeLock;                  // the audio thread only tries it
    ClockBridge* bridge = nullptr;

    std::array<std::vector<float>, 2> cueBuffer, masterBuffer;
    int maxFrames = 0;
    double rate = 48000;
    float gain = 0;
    std::uint64_t lastBlockAt = 0;

    void play (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs, int offset, int frames, std::uint64_t heardAt) noexcept;
    void fade (const session::AudioLoop::Buses&, int frames, bool isFadingOut) noexcept;
};
}
