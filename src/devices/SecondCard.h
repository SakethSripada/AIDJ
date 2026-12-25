#pragma once

#include "devices/ClockBridge.h"
#include "devices/DeviceTypes.h"

namespace spritz::devices
{
/** Headphones on a card of their own, such as the laptop's socket next to a USB interface. It plays what the
    first card puts into the bridge. */
class SecondCard final : private juce::AudioIODeviceCallback
{
public:
    ~SecondCard() override                      { close(); }

    /** The first card has to be open, and must not write into the bridge meanwhile. */
    Status open (juce::AudioIODeviceType&, const std::string& name, int firstChannel, double writeRate, int writeBlock);
    void close();

    bool isOpen() const                         { return device != nullptr; }
    bool hasFailed() const                      { return failed.load(); }
    std::uint32_t blocks() const                { return numBlocks.load(); }
    ClockBridge& bridge()                       { return clocks; }

private:
    std::unique_ptr<juce::AudioIODevice> device;
    ClockBridge clocks;
    std::array<std::vector<float>, 2> buffer;
    std::array<int, 2> channels { 0, 1 };
    std::atomic<bool> failed { false };
    std::atomic<std::uint32_t> numBlocks { 0 };

    void audioDeviceIOCallbackWithContext (const float* const*, int, float* const* outputs, int numOutputs, int frames, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart (juce::AudioIODevice*) override {}
    void audioDeviceStopped() override {}
    void audioDeviceError (const juce::String&) override    { failed = true; }
};
}
