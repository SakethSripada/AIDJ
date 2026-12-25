#include "SoundCard.h"

namespace spritz::devices
{
namespace
{
int pairEnd (int channel)       { return channel < 0 ? 0 : channel + 2; }
}

SoundCard::SoundCard (Player& p, DeviceTypes::List list) : player (p), types (std::move (list))
{
    types.onChange = [this] { compare(); if (onChange) onChange(); };
    types.scan();
    startTimer (1000);
}

SoundCard::~SoundCard()
{
    stopTimer();
    types.onChange = nullptr;
    close();
}

//==============================================================================
Status SoundCard::open (const CardSettings& wanted)
{
    chosen = wanted;
    isWanted = true;
    stream.fadeOut();
    closeFirst();
    problem.clear();
    stream.resume();

    auto* type = types.find (chosen.driver);
    const auto name = type == nullptr || ! chosen.output.empty() ? chosen.output : DeviceTypes::usual (*type);
    Status status = type == nullptr                             ? Error { chosen.driver.empty() ? "This computer has no sound card" : "There is no driver called " + chosen.driver }
                  : name.empty()                                ? Error { "No sound card is connected" }
                  : ! DeviceTypes::has (*type, false, name)     ? Error { name + " isn't connected" }
                                                                : openFirst (*type, name);
    if (! status) problem = status.error().message;
    if (openName.empty()) openName = name;                      // so that it is recognized when it comes
    tell();
    return status;
}

Status SoundCard::openFirst (juce::AudioIODeviceType& type, const std::string& name)
{
    // A microphone that is missing is no reason for silence.
    const auto mic = ! chosen.mic.empty() && DeviceTypes::has (type, true, chosen.mic) ? chosen.mic : std::string();
    std::unique_ptr<juce::AudioIODevice> opened (type.createDevice (toJuce (name), toJuce (mic)));
    if (opened == nullptr) return Error { name + " can't be opened. Another program may be using it alone" };

    const int outputs = opened->getOutputChannelNames().size(), inputs = opened->getInputChannelNames().size();
    if (outputs == 0) return Error { name + " has no outputs" };
    const auto fits = [&] (int pair) { return pair >= 0 && pairEnd (pair) <= outputs; };
    const int master = fits (chosen.master) ? chosen.master : 0;
    const bool isSplit = chosen.split && chosen.headphones.empty() && outputs >= master + 2;
    const int cue = ! isSplit && chosen.headphones.empty() && fits (chosen.cue) && chosen.cue != master ? chosen.cue : CardSettings::none;
    const int booth = fits (chosen.booth) && chosen.booth != master && chosen.booth != cue ? chosen.booth : CardSettings::none;

    Opening wanted;
    wanted.rate = chosen.rate;
    wanted.buffer = chosen.buffer;
    for (const int pair : { master, cue, booth }) if (pair >= 0) wanted.outputs.setRange (pair, juce::jmin (2, outputs - pair), true);
    if (! mic.empty() && chosen.micChannel < inputs) wanted.inputs.setRange (chosen.micChannel, chosen.micIsStereo ? juce::jmin (2, inputs - chosen.micChannel) : 1, true);

    if (const auto status = openDevice (*opened, wanted); ! status) return Error { name + " can't be opened. " + status.error().message };

    const auto activeOut = opened->getActiveOutputChannels(), activeIn = opened->getActiveInputChannels();
    const auto pairOf = [&] (int channel) { return std::array<int, 2> { indexOf (activeOut, channel), channel < 0 ? -1 : indexOf (activeOut, channel + 1) }; };
    routing = { pairOf (master), pairOf (cue), pairOf (booth), { -1, -1 }, isSplit, opened->getOutputLatencyInSamples() / juce::jmax (1.0, opened->getCurrentSampleRate()) };
    if (! wanted.inputs.isZero())
    {
        const int left = indexOf (activeIn, chosen.micChannel), right = indexOf (activeIn, chosen.micChannel + 1);
        routing.mic = { left, chosen.micIsStereo && right >= 0 ? right : left };
    }

    stream.setRouting (routing);
    device = std::move (opened);
    openName = name;
    openDriver = type.getTypeName().toStdString();
    firstWatch = {};
    device->start (&stream);
    if (stream.hasFailed())
    {
        closeFirst();
        return Error { name + " doesn't start" };
    }

    openSecond();
    return Ok {};
}

void SoundCard::openSecond()
{
    closeSecond();
    secondProblem.clear();
    if (chosen.headphones.empty() || device == nullptr) return;

    auto* type = types.find (openDriver);
    if (chosen.headphones == openName) { secondProblem = "It already plays the master"; return; }
    if (type == nullptr || ! DeviceTypes::has (*type, false, chosen.headphones)) { secondProblem = "It isn't connected"; return; }

    const auto status = second.open (*type, chosen.headphones, chosen.headphonesPair, device->getCurrentSampleRate(), device->getCurrentBufferSizeSamples());
    if (! status) { secondProblem = status.error().message; return; }
    secondWatch = {};
    stream.setBridge (&second.bridge());
}

void SoundCard::closeSecond()
{
    stream.setBridge (nullptr);
    second.close();
}

void SoundCard::closeFirst()
{
    closeSecond();
    if (device == nullptr) return;
    device->stop();
    device->close();
    device.reset();
}

void SoundCard::close()
{
    isWanted = false;
    stream.fadeOut();
    closeFirst();
    openName.clear();
    openDriver.clear();
    problem.clear();
    tell();
}

void SoundCard::resume()
{
    stream.resume();
    tell();
}

//==============================================================================
/** A card that has gone away doesn't always say so. It just stops asking for sound. */
void SoundCard::watch (Watch& w, std::uint32_t blocks)
{
    w.still = std::exchange (w.blocks, blocks) == blocks ? w.still + 1 : 0;
}

void SoundCard::look()
{
    watch (firstWatch, stream.blocks());
    watch (secondWatch, second.blocks());
    compare();
}

void SoundCard::compare()
{
    if (! isWanted) return;
    if (device == nullptr) { tryAgain(); return tell(); }

    auto* type = types.find (openDriver);
    if (type == nullptr || ! DeviceTypes::has (*type, false, openName))         lose (openName + " was disconnected");
    else if (stream.hasFailed() || firstWatch.still >= looksUntilStuck)           lose (openName + " has stopped answering");
    else if (const auto usual = DeviceTypes::usual (*type); chosen.output.empty() && usual != openName)
    {
        // Another one was made the system's while this is still there, so that is what a person wants.
        const auto status = open (chosen);
        if (! status) problem = status.error().message;
    }
    else if (! chosen.headphones.empty())
    {
        const bool isThere = DeviceTypes::has (*type, false, chosen.headphones);
        if (second.isOpen() && (! isThere || second.hasFailed() || secondWatch.still >= looksUntilStuck))
        {
            closeSecond();
            secondProblem = isThere ? "It has stopped answering" : "It was disconnected";
        }
        else if (! second.isOpen() && isThere && chosen.headphones != openName) openSecond();
    }

    tell();
}

void SoundCard::lose (std::string why)
{
    closeFirst();
    problem = std::move (why);
}

void SoundCard::tryAgain()
{
    // Not every driver tells what is plugged in, so it is looked up.
    if (openName.empty() && ! chosen.output.empty()) openName = chosen.output;
    types.scan();
    auto* type = types.find (openDriver.empty() ? chosen.driver : openDriver);
    if (type == nullptr) return;
    if (openName.empty()) openName = DeviceTypes::usual (*type);
    if (openName.empty() || ! DeviceTypes::has (*type, false, openName)) return;
    if (const auto status = openFirst (*type, openName); status) problem.clear(); else problem = status.error().message;
}

void SoundCard::tell()
{
    auto now = status();
    now.overloads = told.overloads;             // these are only counted
    if (now == told) return;
    told = now;
    if (onChange) onChange();
}

//==============================================================================
CardStatus SoundCard::status() const
{
    using State = CardStatus::State;
    CardStatus s;
    s.state = device != nullptr ? (stream.isWaiting() ? State::waiting : State::running) : isWanted && ! openDriver.empty() ? State::lost : State::closed;
    s.driver = openDriver;
    s.name = openName;
    s.problem = problem;
    s.headphones = second.isOpen() ? chosen.headphones : std::string();
    s.headphonesProblem = secondProblem;
    if (device == nullptr) return s;

    s.rate = device->getCurrentSampleRate();
    s.buffer = device->getCurrentBufferSizeSamples();
    s.outputs = device->getOutputChannelNames().size();
    s.latency = routing.latency + s.buffer / juce::jmax (1.0, s.rate);
    s.hasCue = second.isOpen() || routing.cue[0] >= 0 || routing.isSplit;
    s.isSplit = routing.isSplit;
    s.hasBooth = routing.booth[0] >= 0;
    s.hasMic = routing.mic[0] >= 0;
    s.overloads = juce::jmax (0, device->getXRunCount());
    return s;
}

CardOptions SoundCard::options() const
{
    CardOptions o;
    if (device == nullptr) return o;
    for (auto r : device->getAvailableSampleRates()) o.rates.push_back (r);
    for (auto b : device->getAvailableBufferSizes()) o.buffers.push_back (b);
    for (auto& n : device->getOutputChannelNames()) o.outputs.push_back (n.toStdString());
    for (auto& n : device->getInputChannelNames()) o.inputs.push_back (n.toStdString());
    return o;
}
}
