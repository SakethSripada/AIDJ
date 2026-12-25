#include "DeviceTypes.h"
#include <algorithm>
#include <cmath>

namespace spritz::devices
{
juce::String toJuce (const std::string& s)      { return juce::String::fromUTF8 (s.data(), (int) s.size()); }

DeviceTypes::List DeviceTypes::ofSystem()
{
    List list;
    juce::AudioDeviceManager().createAudioDeviceTypes (list);
    return list;
}

DeviceTypes::DeviceTypes (List l) : types (std::move (l))
{
    for (auto* t : types) t->addListener (this);
}

DeviceTypes::~DeviceTypes()     { for (auto* t : types) t->removeListener (this); }
void DeviceTypes::scan()        { for (auto* t : types) t->scanForDevices(); }

std::vector<CardInfo> DeviceTypes::list (bool isInput) const
{
    std::vector<CardInfo> cards;
    for (auto* t : types)
    {
        const auto names = t->getDeviceNames (isInput);
        const int usualIndex = t->getDefaultDeviceIndex (isInput);
        for (int i = 0; i < names.size(); ++i) cards.push_back ({ t->getTypeName().toStdString(), names[i].toStdString(), i == usualIndex });
    }
    return cards;
}

std::vector<CardInfo> DeviceTypes::outputs() const      { return list (false); }
std::vector<CardInfo> DeviceTypes::inputs() const       { return list (true); }

std::vector<std::string> DeviceTypes::drivers() const
{
    std::vector<std::string> names;
    for (auto* t : types) names.push_back (t->getTypeName().toStdString());
    return names;
}

juce::AudioIODeviceType* DeviceTypes::find (const std::string& driver) const
{
    for (auto* t : types) if (t->getTypeName() == toJuce (driver)) return t;
    if (! driver.empty()) return nullptr;
    for (auto* t : types) if (! t->getDeviceNames (false).isEmpty()) return t;
    return nullptr;
}

bool DeviceTypes::has (const juce::AudioIODeviceType& type, bool isInput, const std::string& name)
{
    return type.getDeviceNames (isInput).contains (toJuce (name));
}

std::string DeviceTypes::usual (const juce::AudioIODeviceType& type)
{
    const auto names = type.getDeviceNames (false);
    const int index = type.getDefaultDeviceIndex (false);
    return names.isEmpty() ? std::string() : names[juce::isPositiveAndBelow (index, names.size()) ? index : 0].toStdString();
}

//==============================================================================
namespace
{
template <typename Number>
Number nearest (const juce::Array<Number>& available, Number wanted)
{
    Number best = wanted;
    double least = 1.0e12;
    for (auto a : available)
        if (const double distance = std::abs ((double) a - (double) wanted); distance < least) { best = a; least = distance; }
    return best;
}
}

Status openDevice (juce::AudioIODevice& device, const Opening& wanted)
{
    // Without a wish the card keeps the rate that it has, because other programs may be playing.
    const auto rates = device.getAvailableSampleRates();
    const double current = device.getCurrentSampleRate();
    const double rate = nearest (rates, wanted.rate > 0 ? wanted.rate : rates.contains (current) ? current : 48000.0);

    // About 6 ms: safe on any computer of the last ten years, and short enough to scratch.
    const auto bufferFor = [&] { return nearest (device.getAvailableBufferSizes(), wanted.buffer > 0 ? wanted.buffer : rate > 100000 ? 1024 : rate > 50000 ? 512 : 256); };
    int buffer = bufferFor();
    auto problem = device.open (wanted.inputs, wanted.outputs, rate, buffer);

    // What is available can depend on the rate, which is known only now.
    if (problem.isEmpty() && bufferFor() != buffer)
    {
        buffer = bufferFor();
        problem = device.open (wanted.inputs, wanted.outputs, rate, buffer);
    }

    if (problem.isEmpty() && ! device.isOpen()) problem = "It doesn't answer";
    return problem.isEmpty() ? Status (Ok {}) : Status (Error { problem.toStdString() });
}

int indexOf (const juce::BigInteger& active, int channel)
{
    if (channel < 0 || ! active[channel]) return -1;
    int index = 0;
    for (int c = 0; c < channel; ++c) index += active[c] ? 1 : 0;
    return index;
}
}
