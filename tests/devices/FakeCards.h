#pragma once

#include "devices/SoundCard.h"
#include <cmath>
#include <set>

namespace spritz::test
{
/** Cards that exist only here. A test plugs them in and out, and asks for blocks by hand. */
struct FakeCard
{
    std::string name;
    int outputs = 2, inputs = 0;
    std::vector<double> rates { 44100, 48000 };
    bool refuses = false;

    juce::AudioIODeviceCallback* callback = nullptr;
    int active = 0, block = 0, timesOpened = 0;
    std::vector<std::vector<float>> heard;      // by active channel, since it was last started
    float micLevel = 0;

    void run (int blocks);
};

class FakeDevice final : public juce::AudioIODevice
{
public:
    explicit FakeDevice (FakeCard& c) : AudioIODevice (c.name, "Fake"), card (c) {}
    ~FakeDevice() override                                  { close(); }

    juce::StringArray getOutputChannelNames() override      { return names (card.outputs); }
    juce::StringArray getInputChannelNames() override       { return names (card.inputs); }
    juce::Array<double> getAvailableSampleRates() override  { return juce::Array<double> (card.rates.data(), (int) card.rates.size()); }
    juce::Array<int> getAvailableBufferSizes() override     { return { 64, 128, 256, 512 }; }
    int getDefaultBufferSize() override                     { return 512; }

    juce::String open (const juce::BigInteger& in, const juce::BigInteger& out, double r, int b) override
    {
        if (card.refuses) return "Busy";
        input = in; output = out; rate = r; card.block = b;
        ++card.timesOpened;
        opened = true;
        return {};
    }

    void close() override                                   { stop(); opened = false; }
    bool isOpen() override                                  { return opened; }
    void start (juce::AudioIODeviceCallback* c) override
    {
        card.active = output.countNumberOfSetBits();
        card.heard.assign ((std::size_t) card.active, {});
        c->audioDeviceAboutToStart (this);
        card.callback = c;
    }
    void stop() override                                    { if (auto* c = std::exchange (card.callback, nullptr)) c->audioDeviceStopped(); }
    bool isPlaying() override                               { return card.callback != nullptr; }
    juce::String getLastError() override                    { return {}; }
    int getCurrentBufferSizeSamples() override              { return card.block; }
    double getCurrentSampleRate() override                  { return rate; }
    int getCurrentBitDepth() override                       { return 24; }
    juce::BigInteger getActiveOutputChannels() const override { return output; }
    juce::BigInteger getActiveInputChannels() const override  { return input; }
    int getOutputLatencyInSamples() override                { return 100; }
    int getInputLatencyInSamples() override                 { return 100; }

private:
    FakeCard& card;
    juce::BigInteger input, output;
    double rate = 48000;
    bool opened = false;

    static juce::StringArray names (int n)
    {
        juce::StringArray list;
        for (int i = 1; i <= n; ++i) list.add ("Channel " + juce::String (i));
        return list;
    }
};

inline void FakeCard::run (int blocks)
{
    for (int i = 0; i < blocks && callback != nullptr; ++i)
    {
        std::vector<std::vector<float>> out ((std::size_t) active, std::vector<float> ((std::size_t) block, 9.0f));
        std::vector<float> microphone ((std::size_t) block, micLevel);
        std::vector<float*> outs;
        for (auto& o : out) outs.push_back (o.data());
        const float* in = microphone.data();
        callback->audioDeviceIOCallbackWithContext (&in, 1, outs.data(), active, block, {});
        for (std::size_t c = 0; c < out.size(); ++c) heard[c].insert (heard[c].end(), out[c].begin(), out[c].end());
    }
}

/** The driver of them. */
class FakeType final : public juce::AudioIODeviceType
{
public:
    FakeType() : AudioIODeviceType ("Fake") {}

    std::map<std::string, FakeCard> cards;
    std::set<std::string> plugged;
    std::string usual;

    void plug (FakeCard card)
    {
        const auto name = card.name;
        cards[name] = std::move (card);
        plugged.insert (name);
        if (usual.empty()) usual = name;
        callDeviceChangeListeners();
    }

    void unplug (const std::string& name)
    {
        plugged.erase (name);
        cards[name].callback = nullptr;         // it just stops asking
        if (usual == name) usual = plugged.empty() ? std::string() : *plugged.begin();
        callDeviceChangeListeners();
    }

    void plugAgain (const std::string& name)    { plugged.insert (name); callDeviceChangeListeners(); }

    void scanForDevices() override {}
    juce::StringArray getDeviceNames (bool isInput) const override
    {
        juce::StringArray list;
        for (auto& name : plugged) if ((isInput ? cards.at (name).inputs : cards.at (name).outputs) > 0) list.add (name);
        return list;
    }
    int getDefaultDeviceIndex (bool isInput) const override                 { return getDeviceNames (isInput).indexOf (juce::String (usual)); }
    int getIndexOfDevice (juce::AudioIODevice* d, bool isInput) const override { return getDeviceNames (isInput).indexOf (d->getName()); }
    bool hasSeparateInputsAndOutputs() const override                       { return true; }
    juce::AudioIODevice* createDevice (const juce::String& output, const juce::String&) override
    {
        const auto found = cards.find (output.toStdString());
        return found != cards.end() && plugged.contains (found->first) ? new FakeDevice (found->second) : nullptr;
    }
};

/** Counts frames, so that a lost or repeated one shows. The master is a ramp, the others are levels. */
struct CountingPlayer final : devices::Player
{
    double rate = 0;
    std::int64_t position = 0;
    int calls = 0;
    float mic = 0;

    void prepare (double r, int) override       { rate = r; }
    void process (const session::AudioLoop::Buses& b, int frames, std::uint64_t) noexcept override
    {
        ++calls;
        for (int i = 0; i < frames; ++i)
        {
            for (auto* m : b.master) if (m != nullptr) m[i] = 0.5f;
            for (auto* c : b.cue) if (c != nullptr) c[i] = 0.25f;
            for (auto* o : b.booth) if (o != nullptr) o[i] = 0.125f;
        }
        if (b.mic[0] != nullptr) mic = b.mic[0][frames - 1];
        position += frames;
    }
};
}
