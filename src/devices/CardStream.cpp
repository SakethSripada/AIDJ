#include "CardStream.h"
#include "devices/Clock.h"
#include "dsp/core/Denormals.h"
#include <algorithm>

namespace spritz::devices
{
void CardStream::setBridge (ClockBridge* b)
{
    const juce::SpinLock::ScopedLockType hold (bridgeLock);
    bridge = b;
}

void CardStream::audioDeviceAboutToStart (juce::AudioIODevice* device)
{
    // Also called when the system has changed the rate or size of the blocks by itself.
    rate = device->getCurrentSampleRate();
    maxFrames = std::max (16, device->getCurrentBufferSizeSamples());
    for (auto* buffer : { &cueBuffer, &masterBuffer }) for (auto& channel : *buffer) channel.assign ((std::size_t) maxFrames, 0.0f);
    player.prepare (rate, maxFrames);
    gain = 0;
    failed = false;
    auto was = State::silent;
    state.compare_exchange_strong (was, State::plays);
    was = State::fades;
    state.compare_exchange_strong (was, State::plays);
}

void CardStream::fadeOut()
{
    auto was = State::plays;
    if (! state.compare_exchange_strong (was, State::fades)) return;
    for (int i = 0; i < 60 && state.load() == State::fades; ++i) juce::Thread::sleep (2);
}

void CardStream::resume()
{
    ignoresGap = true;
    state = State::plays;
}

void CardStream::audioDeviceIOCallbackWithContext (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs, int frames,
                                                   const juce::AudioIODeviceCallbackContext& context)
{
    const dsp::ScopedNoDenormals noDenormals;
    for (int c = 0; c < numOutputs; ++c) if (outputs[c] != nullptr) std::fill_n (outputs[c], frames, 0.0f);

    const auto now = clock();
    const double gap = lastBlockAt != 0 && now > lastBlockAt ? (double) (now - lastBlockAt) * 1.0e-9 : 0.0;
    lastBlockAt = now;
    numBlocks.fetch_add (1, std::memory_order_relaxed);

    if (! ignoresGap.exchange (false) && gap > longestGap) state = State::waits;
    else if (gap > 0.5) gain = 0;               // whatever it was, sound begins anew

    const auto current = state.load();
    if (current == State::waits || current == State::silent || maxFrames == 0) return;

    const auto heardAt = context.hostTimeNs != nullptr ? steadyFromHost (*context.hostTimeNs) + (std::uint64_t) (routing.latency * 1.0e9)
                                                       : steadyNow() + (std::uint64_t) (((double) frames / rate + routing.latency) * 1.0e9);
    for (int done = 0; done < frames; done += maxFrames)
        play (inputs, numInputs, outputs, numOutputs, done, std::min (maxFrames, frames - done), heardAt + (std::uint64_t) (done / rate * 1.0e9));

    if (current == State::fades && gain <= 0) state = State::silent;
}

void CardStream::play (const float* const* inputs, int numInputs, float* const* outputs, int numOutputs, int offset, int frames, std::uint64_t heardAt) noexcept
{
    const auto output = [&] (int c) -> float* { return c >= 0 && c < numOutputs && outputs[c] != nullptr ? outputs[c] + offset : nullptr; };
    const auto input = [&] (int c) -> const float* { return c >= 0 && c < numInputs && inputs[c] != nullptr ? inputs[c] + offset : nullptr; };

    const juce::SpinLock::ScopedTryLockType hold (bridgeLock);
    const bool feedsBridge = hold.isLocked() && bridge != nullptr;

    session::AudioLoop::Buses buses;
    for (std::size_t i = 0; i < 2; ++i)
    {
        buses.master[i] = routing.isSplit ? masterBuffer[i].data() : output (routing.master[i]);
        buses.booth[i] = output (routing.booth[i]);
        buses.cue[i] = feedsBridge || routing.isSplit ? cueBuffer[i].data() : output (routing.cue[i]);
        buses.mic[i] = input (routing.mic[i]);
    }

    player.process (buses, frames, heardAt);
    fade (buses, frames, state.load (std::memory_order_relaxed) == State::fades);
    if (routing.isSplit)
    {
        // Half of the sum, so that what is in the middle keeps its level and nothing gets louder than it was.
        const auto toOne = [frames] (const std::array<float*, 2>& bus, float* to) { if (to != nullptr) for (int i = 0; i < frames; ++i) to[i] = 0.5f * (bus[0][i] + bus[1][i]); };
        toOne (buses.master, output (routing.master[0]));
        toOne (buses.cue, output (routing.master[1]));
    }
    if (feedsBridge) bridge->write (buses.cue[0], buses.cue[1], frames, steadyNow());
}

void CardStream::fade (const session::AudioLoop::Buses& buses, int frames, bool isFadingOut) noexcept
{
    if (gain >= 1.0f && ! isFadingOut) return;
    const float step = (float) ((isFadingOut ? -1.0 : 1.0) / (0.02 * rate)), start = gain;

    for (auto* bus : { &buses.master, &buses.cue, &buses.booth })
        for (auto* channel : *bus)
            if (channel != nullptr)
                for (int i = 0; i < frames; ++i) channel[i] *= std::clamp (start + step * (float) (i + 1), 0.0f, 1.0f);

    gain = std::clamp (start + step * (float) frames, 0.0f, 1.0f);
}
}
