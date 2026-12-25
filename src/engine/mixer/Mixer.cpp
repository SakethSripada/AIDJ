#include "engine/mixer/Mixer.h"
#include "dsp/core/Denormals.h"
#include "dsp/delay/BlockDelay.h"
#include "engine/mixer/Crossfader.h"
#include "engine/mixer/Outputs.h"
#include "engine/mixer/Sampler.h"
#include "engine/mixer/Strip.h"
#include "engine/mixer/Talkover.h"

namespace spritz::engine
{
using namespace mix;

struct Mixer::Impl
{
    explicit Impl (const Config& config)
    {
        for (int d = 0; d < std::clamp (config.decks, 1, maxDecks); ++d)
            strips.push_back (std::make_unique<Strip> (config.sampleRate, ((std::uint64_t) config.seed << 8) + (std::uint64_t) d * 4));

        crossfader.prepare (config.sampleRate);
        sampler.prepare (config.sampleRate);
        talkover.prepare (config.sampleRate);
        outputs.prepare (config.sampleRate);

        for (auto& d : deckDelays) d.prepare (outputs.latency(), quantum);
        usualTempo = 2.0 / config.sampleRate;
        lastTempo = usualTempo;
    }

    void reset()
    {
        for (auto& s : strips) s->reset();
        for (auto& d : deckDelays) d.reset();
        crossfader.reset();
        sampler.reset();
        talkover.reset();
        outputs.reset();
        levels = {};
        power = {};
        quantaMeasured = 0;
        lastTempo = usualTempo;
    }

    void process (std::array<DeckSound, maxDecks>&, const ParamBlock&, MixerTime, const Output&);
    void processDeck (std::size_t, DeckSound&, const ParamBlock&, const MixerTime&);
    void finishDeck (std::size_t, const ParamBlock&, const MixerTime&, const Output&);
    Levels takeLevels();

    std::vector<std::unique_ptr<Strip>> strips;
    std::array<dsp::BlockDelay, maxDecks> deckDelays;           // brings the decks' own outputs in line with the master
    std::array<bool, maxDecks> isHeard {};
    Crossfader crossfader;
    Sampler sampler;
    Talkover talkover;
    Outputs outputs;
    Outputs::Buses buses;
    StereoBlock voice;

    Levels levels;
    std::array<std::array<float, numStems>, maxDecks> power {};
    int quantaMeasured = 0;
    double usualTempo, lastTempo;
};

void Mixer::Impl::processDeck (std::size_t d, DeckSound& sound, const ParamBlock& params, const MixerTime& time)
{
    auto& strip = *strips[d];
    const auto& p = params.decks[d];
    isHeard[d] = strip.processSound (sound, p, time);

    if (isHeard[d])
    {
        const auto& block = strip.beforeFader();
        add (buses.cue, block, p[(std::size_t) DeckParam::cue]);
        crossfader.listen (block, p[(std::size_t) DeckParam::fader].end, p[(std::size_t) DeckParam::crossfaderSide].end);

        for (std::size_t c = 0; c < 2; ++c)
            levels.deckPeakBeforeFader[d][c] = std::max (levels.deckPeakBeforeFader[d][c], peakOf (block.channels[c]));

        for (std::size_t s = 0; s < (std::size_t) numStems; ++s)
            power[d][s] += strip.stemPower()[s];
    }
}

void Mixer::Impl::finishDeck (std::size_t d, const ParamBlock& params, const MixerTime& time, const Output& out)
{
    auto& strip = *strips[d];
    const Ramp gain = crossfader.gainFor (params.decks[d][(std::size_t) DeckParam::crossfaderSide]);

    if (strip.processFader (params.decks[d], gain, time))
    {
        add (buses.music, strip.output());

        for (std::size_t c = 0; c < 2; ++c)
            levels.deckPeak[d][c] = std::max (levels.deckPeak[d][c], peakOf (strip.output().channels[c]));
    }

    if (strip.takeBad())
        levels.badDecks |= 1u << d;

    if (out.decks[d][0] != nullptr && out.decks[d][1] != nullptr)
    {
        auto& delay = deckDelays[d];
        delay.push (strip.output().channels[0].data(), strip.output().channels[1].data(), quantum);
        for (std::size_t c = 0; c < 2; ++c)
            std::copy_n (delay.delayed (c), quantum, out.decks[d][c]);
    }
}

void Mixer::Impl::process (std::array<DeckSound, maxDecks>& decks, const ParamBlock& params, MixerTime time, const Output& out)
{
    const dsp::ScopedNoDenormals noDenormals;
    const auto master = [&] (MasterParam p) { return params.master[(std::size_t) p]; };

    // While the set is held its clock stands still. What depends on the length of a beat keeps the last one.
    if (time.beatsPerFrame > 0) lastTempo = time.beatsPerFrame;
    time.beatsPerFrame = lastTempo;

    clear (buses.music);
    clear (buses.cue);
    crossfader.begin (master (MasterParam::crossfader), master (MasterParam::crossfaderCurve));

    for (std::size_t d = 0; d < strips.size(); ++d) processDeck (d, decks[d], params, time);
    for (std::size_t d = 0; d < strips.size(); ++d) finishDeck (d, params, time, out);
    crossfader.finish();

    for (std::size_t d = strips.size(); d < out.decks.size(); ++d)
        for (auto* channel : out.decks[d])
            if (channel != nullptr) std::fill_n (channel, quantum, 0.0f);

    StereoBlock samples;
    if (sampler.process (samples, time)) add (buses.music, samples, master (MasterParam::samplerGain));

    buses.voice = nullptr;

    if (out.mic[0] != nullptr)
    {
        applyGain (buses.music, talkover.process (out.mic, master (MasterParam::micGain), master (MasterParam::micDuck).end, voice));
        buses.voice = &voice;
    }

    outputs.process (buses, params.master, out);
    ++quantaMeasured;
}

Mixer::Levels Mixer::Impl::takeLevels()
{
    auto result = std::exchange (levels, {});

    for (std::size_t d = 0; d < power.size(); ++d)
        for (std::size_t s = 0; s < power[d].size(); ++s)
            result.stemLevel[d][s] = std::sqrt (power[d][s] / (float) std::max (1, quantaMeasured));

    power = {};
    quantaMeasured = 0;
    result.masterPeak = std::exchange (outputs.masterPeak, {});
    result.cuePeak = std::exchange (outputs.cuePeak, {});
    result.limiterReduction = std::exchange (outputs.reduction, 0.0f);
    result.shortTermLoudness = outputs.shortTermLoudness();
    return result;
}

Mixer::Mixer (const Config& config) : impl (std::make_unique<Impl> (config)) {}
Mixer::~Mixer() = default;

void Mixer::process (std::array<DeckSound, maxDecks>& decks, const ParamBlock& params, const MixerTime& time, const Output& out) noexcept
{
    impl->process (decks, params, time, out);
}

void Mixer::reset() noexcept                            { impl->reset(); }
void Mixer::stopSample (int slot) noexcept              { impl->sampler.stop (slot); }
bool Mixer::isPlaying (int slot) const noexcept         { return impl->sampler.isPlaying (slot); }
Mixer::Levels Mixer::takeLevels() noexcept              { return impl->takeLevels(); }
int Mixer::latency() const noexcept                     { return impl->outputs.latency(); }

void Mixer::playSample (int slot, const PcmAsset& asset, float gain, bool loops, double lengthBeats, bool inSync, Frame offset, Frame length, int delay) noexcept
{
    impl->sampler.play (slot, asset, gain, loops, lengthBeats, inSync, offset, length, delay);
}
}
