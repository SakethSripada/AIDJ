#include "Ports.h"
#include <algorithm>
#include <chrono>

namespace spritz::midi
{
namespace
{
using namespace std::chrono_literals;

/** The output that belongs to an input. Systems give the two different ids, and Windows sometimes numbers one of
    them ("2- DDJ-400"), so the second of two equal inputs gets the second of two equal outputs. */
juce::String outputFor (const juce::MidiDeviceInfo& input)
{
    int place = 0;
    for (auto& i : juce::MidiInput::getAvailableDevices())
    {
        if (i.identifier == input.identifier) break;
        place += i.name == input.name;
    }

    const auto outputs = juce::MidiOutput::getAvailableDevices();
    for (auto& o : outputs)
        if (o.name == input.name && place-- == 0) return o.identifier;

    const auto bare = [] (const juce::String& name) { return name.fromLastOccurrenceOf ("- ", false, false).trim(); };
    for (auto& o : outputs)
        if (bare (o.name) == bare (input.name)) return o.identifier;

    return {};
}
}

double Ports::now()
{
    return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count();
}

Ports::Ports (Controllers& c) : controllers (c)
{
    look();
    connection = juce::MidiDeviceListConnection::make ([this] { look(); });
    thread = std::thread ([this] { run(); });
}

Ports::~Ports()
{
    connection.reset();
    for (auto& [id, port] : ports) port->input->stop();
    controllers.finish();

    for (const auto end = now() + 0.5; now() < end && ! controllers.isDrained();) std::this_thread::sleep_for (2ms);
    {
        const std::lock_guard lock (wakeMutex);
        shouldStop = true;
    }
    wake.notify_one();
    thread.join();

    for (auto& [id, port] : ports) close (std::move (port));
}

void Ports::Port::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    owner.controllers.receive (id, { m.getRawData(), (std::size_t) m.getRawDataSize() }, now());

    // The lamp of what was pressed shouldn't wait for the next round.
    {
        const std::lock_guard lock (owner.wakeMutex);
        owner.hasNews = true;
    }
    owner.wake.notify_one();
}

void Ports::look()
{
    const auto present = juce::MidiInput::getAvailableDevices();
    const auto isPresent = [&] (const juce::String& id) { return std::any_of (present.begin(), present.end(), [&] (auto& d) { return d.identifier == id; }); };
    bool hasChanged = false;
    refused.clear();

    std::vector<std::unique_ptr<Port>> gone;
    {
        const std::lock_guard lock (portsMutex);
        for (auto i = ports.begin(); i != ports.end();)
        {
            if (isPresent (i->first))
            {
                ++i;
                continue;
            }
            gone.push_back (std::move (i->second));
            i = ports.erase (i);
        }
    }
    for (auto& port : gone)
    {
        controllers.disconnect (port->id);
        close (std::move (port));
        hasChanged = true;
    }

    for (auto& device : present)
    {
        if (ports.contains (device.identifier)) continue;

        // Loops of the system would send our own lamps back to us.
        if (device.name.containsIgnoreCase ("Midi Through")) continue;

        if (auto port = open (device))
        {
            const std::lock_guard lock (portsMutex);
            ports[device.identifier] = std::move (port);
            hasChanged = true;
        }
        else
            refused.push_back (device.name.toStdString() + " can't be opened. Another program may be using it.");
    }

    if (hasChanged && onChange) onChange();
}

std::unique_ptr<Ports::Port> Ports::open (const juce::MidiDeviceInfo& device)
{
    auto port = std::make_unique<Port> (*this, device.identifier);
    port->input = juce::MidiInput::openDevice (device.identifier, port.get());
    if (port->input == nullptr) return {};

    if (const auto id = outputFor (device); id.isNotEmpty()) port->output = juce::MidiOutput::openDevice (id);
    controllers.connect (port->id, device.name.toStdString());
    port->input->start();
    return port;
}

void Ports::close (std::unique_ptr<Port> port)
{
    if (port->input) port->input->stop();
}

void Ports::run()
{
    auto last = now();
    while (true)
    {
        const bool isBusy = controllers.tick (now());
        sendAll (now());

        std::unique_lock lock (wakeMutex);
        wake.wait_for (lock, isBusy ? 1ms : 10ms, [this] { return hasNews || shouldStop; });
        if (shouldStop) return;
        hasNews = false;
        lock.unlock();

        // Nobody else tells that the computer was asleep, after which devices have forgotten their lamps.
        if (now() - last > 3) controllers.refresh();
        last = now();
    }
}

void Ports::sendAll (double time)
{
    const std::lock_guard lock (portsMutex);
    for (auto& [id, port] : ports)
        for (auto& bytes : controllers.output (port->id, time))
            if (port->output) port->output->sendMessageNow (juce::MidiMessage (bytes.data(), (int) bytes.size()));
}
}
