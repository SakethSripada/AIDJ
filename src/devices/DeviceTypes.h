#pragma once

#include "base/Result.h"
#include "devices/CardSettings.h"
#include <juce_audio_devices/juce_audio_devices.h>
#include <memory>
#include <optional>

namespace spritz::devices
{
/** The drivers of the system and the cards that each knows. juce::AudioDeviceManager isn't used, because it goes
    over to the default card when one is unplugged: in a club that is the laptop's own speaker. */
class DeviceTypes final : private juce::AudioIODeviceType::Listener
{
public:
    using List = juce::OwnedArray<juce::AudioIODeviceType>;
    static List ofSystem();

    explicit DeviceTypes (List);
    ~DeviceTypes() override;

    /** Looks what is plugged in. */
    void scan();

    std::vector<CardInfo> outputs() const, inputs() const;
    std::vector<std::string> drivers() const;
    /** The driver of that name, or else the first that has a card. */
    juce::AudioIODeviceType* find (const std::string& driver) const;
    static bool has (const juce::AudioIODeviceType&, bool isInput, const std::string& name);
    static std::string usual (const juce::AudioIODeviceType&);

    /** Something was plugged in or out. Message thread. */
    std::function<void()> onChange;

private:
    List types;

    std::vector<CardInfo> list (bool isInput) const;
    void audioDeviceListChanged() override      { if (onChange) onChange(); }
};

/** Opens a card with the settings nearest to those wanted. */
struct Opening
{
    juce::BigInteger inputs, outputs;
    double rate = 0;
    int buffer = 0;
};
Status openDevice (juce::AudioIODevice&, const Opening&);

/** Where a channel of the card is among those that were opened, or -1. */
int indexOf (const juce::BigInteger& active, int channel);

juce::String toJuce (const std::string&);
}
