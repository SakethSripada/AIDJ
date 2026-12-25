#include "SecondCard.h"
#include "devices/Clock.h"
#include "dsp/core/Denormals.h"

namespace spritz::devices
{
Status SecondCard::open (juce::AudioIODeviceType& type, const std::string& name, int first, double writeRate, int writeBlock)
{
    close();
    device.reset (type.createDevice (toJuce (name), {}));
    if (device == nullptr) return Error { "It can't be opened" };

    const int available = device->getOutputChannelNames().size();
    if (first >= available) first = 0;
    Opening wanted;
    wanted.outputs.setRange (first, juce::jmin (2, available), true);
    wanted.rate = writeRate;

    if (const auto status = openDevice (*device, wanted); ! status)
    {
        device.reset();
        return status;
    }

    const auto active = device->getActiveOutputChannels();
    channels = { indexOf (active, first), indexOf (active, first + 1) };
    const int block = juce::jmax (16, device->getCurrentBufferSizeSamples());
    for (auto& b : buffer) b.assign ((std::size_t) block, 0.0f);
    clocks.prepare (writeRate, writeBlock, device->getCurrentSampleRate(), block);
    failed = false;
    device->start (this);
    return Ok {};
}

void SecondCard::close()
{
    if (device == nullptr) return;
    device->stop();
    device->close();
    device.reset();
}

void SecondCard::audioDeviceIOCallbackWithContext (const float* const*, int, float* const* outputs, int numOutputs, int frames, const juce::AudioIODeviceCallbackContext&)
{
    const dsp::ScopedNoDenormals noDenormals;
    numBlocks.fetch_add (1, std::memory_order_relaxed);
    for (int c = 0; c < numOutputs; ++c) if (outputs[c] != nullptr) std::fill_n (outputs[c], frames, 0.0f);

    const auto now = steadyNow();
    for (int done = 0; done < frames;)
    {
        const int count = juce::jmin (frames - done, (int) buffer[0].size());
        clocks.read (buffer[0].data(), buffer[1].data(), count, now);
        const auto channel = [&] (int c) -> float* { return c >= 0 && c < numOutputs ? outputs[c] : nullptr; };
        auto *left = channel (channels[0]), *right = channel (channels[1]);
        if (left != nullptr && right == nullptr) juce::FloatVectorOperations::addWithMultiply (buffer[0].data(), buffer[1].data(), 1.0f, count);
        if (left != nullptr) std::copy_n (buffer[0].data(), count, left + done);
        if (right != nullptr) std::copy_n (buffer[1].data(), count, right + done);
        done += count;
    }
}
}
