#pragma once

#include "midi/Controllers.h"
#include <atomic>
#include <condition_variable>
#include <functional>
#include <juce_audio_devices/juce_audio_devices.h>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

/** Connects Controllers with the MIDI ports of the computer: opens every one of them, also those that are plugged in
    later, and sends the lamps. Message thread, except where it says otherwise. */
namespace spritz::midi
{
class Ports
{
public:
    explicit Ports (Controllers&);
    ~Ports();                                       // puts the lamps out, for at most half a second

    /** A device came or went. */
    std::function<void()> onChange;

    /** Devices that are there but can't be used, and why: on Windows a port belongs to one program at a time. */
    std::vector<std::string> problems() const       { return refused; }

    /** The clock that the times of Controllers come from. Any thread. */
    static double now();

private:
    struct Port : juce::MidiInputCallback
    {
        Port (Ports& p, juce::String i) : owner (p), id (i.toStdString()) {}
        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;

        Ports& owner;
        const std::string id;
        std::unique_ptr<juce::MidiInput> input;
        std::unique_ptr<juce::MidiOutput> output;
    };

    void look();
    std::unique_ptr<Port> open (const juce::MidiDeviceInfo&);
    void close (std::unique_ptr<Port>);
    void run();
    void sendAll (double);

    Controllers& controllers;
    std::vector<std::string> refused;

    std::mutex portsMutex;                          // held while sending, so that no port is closed meanwhile
    std::map<juce::String, std::unique_ptr<Port>> ports;

    std::mutex wakeMutex;
    std::condition_variable wake;
    bool hasNews = false, shouldStop = false;

    juce::MidiDeviceListConnection connection;
    std::thread thread;
};
}
