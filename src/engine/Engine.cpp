#include "engine/Engine.h"
#include "dsp/core/Denormals.h"
#include "engine/Player.h"
#include "engine/mixer/Mixer.h"
#include <algorithm>
#include <mutex>

namespace spritz::engine
{
namespace
{
constexpr float pauseFadeSeconds = 0.02f;

class MixerSampler final : public SamplePlayer
{
public:
    explicit MixerSampler (Mixer& m) : mixer (m) {}

    void play (int slot, const PcmAsset& asset, float gain, bool loops, double beats, bool inSync, Frame offset, Frame length, int delay) noexcept override
    {
        mixer.playSample (slot, asset, gain, loops, beats, inSync, offset, length, delay);
    }

    void stop (int slot) noexcept override                  { mixer.stopSample (slot); }
    bool isPlaying (int slot) const noexcept override       { return mixer.isPlaying (slot); }

private:
    Mixer& mixer;
};

/** Calls something for every buffer that is there. */
template <typename Use>
void forEachBuffer (const Output& out, Use use)
{
    const auto both = [&] (const std::array<float*, 2>& bus)
    {
        for (float* const channel : bus)
            if (channel != nullptr) use (channel);
    };

    both (out.master);
    both (out.cue);
    both (out.booth);
    for (const auto& deck : out.decks) both (deck);
}
}

struct Engine::Impl
{
    explicit Impl (const Config& c)
        : config (c), player (c), mixer (c), sampler (mixer), pauseStep (quantum / (pauseFadeSeconds * (float) c.sampleRate))
    {
        publish (0, 0);
    }

    void render (const Output& out) noexcept
    {
        const dsp::ScopedNoDenormals noDenormals;
        player.receive (&sampler);

        const float before = level;
        level = std::clamp (level + (player.isPaused() ? -pauseStep : pauseStep), 0.0f, 1.0f);

        if (level == 0 && before == 0)
        {
            forEachBuffer (out, [] (float* x) { std::fill_n (x, quantum, 0.0f); });
            framesSinceSnapshot += quantum;
            return;
        }

        MixerTime when;
        player.render (sounds, params, when, &sampler);
        mixer.process (sounds, params, when, out);
        framesSinceSnapshot += quantum;

        if (before < 1 || level < 1)
        {
            forEachBuffer (out, [&] (float* x)
            {
                for (int i = 0; i < quantum; ++i) x[i] *= before + (level - before) * (float) i / (float) quantum;
            });
        }
    }

    void publish (std::uint64_t hostTimeNs, float load) noexcept
    {
        player.describe (picture);
        const auto levels = mixer.takeLevels();

        for (std::size_t d = 0; d < maxDecks; ++d)
        {
            picture.decks[d].peak = levels.deckPeak[d];
            picture.decks[d].peakBeforeFader = levels.deckPeakBeforeFader[d];
            picture.decks[d].stemLevel = levels.stemLevel[d];
            if ((levels.badDecks >> d) & 1u) player.report (Event::Kind::badSamples, d);
        }

        picture.samplesPlaying = 0;
        for (int slot = 0; slot < numSampleSlots; ++slot)
            if (mixer.isPlaying (slot)) picture.samplesPlaying |= 1u << slot;

        picture.hostTimeNs = hostTimeNs;
        picture.masterPeak = levels.masterPeak;
        picture.cuePeak = levels.cuePeak;
        picture.limiterReduction = levels.limiterReduction;
        picture.shortTermLoudness = levels.shortTermLoudness;
        picture.load = load;
        published.write (picture);

        if (load > 1 && ! config.isOffline)
            player.report (Event::Kind::blockLate, (std::uint64_t) ((load - 1) * 1.0e6f * (float) framesSinceSnapshot / (float) config.sampleRate));

        framesSinceSnapshot = 0;
    }

    /** The queues of the player take one writer and one reader. Buttons, the session and the loader are several. */
    template <typename Use>
    auto fromOutside (Use use)
    {
        const std::lock_guard lock (outside);
        return use (player);
    }

    std::mutex outside;
    const Config config;
    Player player;
    Mixer mixer;
    MixerSampler sampler;

    std::array<DeckSound, maxDecks> sounds;
    ParamBlock params;
    float level = 1, pauseStep;                             // of everything, for pausing
    Frame framesSinceSnapshot = 0;

    Snapshot picture;
    Seqlock<Snapshot> published;
};

Engine::Engine (const Config& c) : impl (std::make_unique<Impl> (c)) {}
Engine::~Engine() = default;

const Config& Engine::config() const                                    { return impl->config; }
void Engine::publish (std::shared_ptr<const CompiledPlan> plan)         { impl->fromOutside ([&] (Player& p) { p.publish (std::move (plan)); }); }
void Engine::load (int deck, DeckMedia media)                           { impl->fromOutside ([&] (Player& p) { p.load (deck, std::move (media)); }); }
void Engine::replaceAsset (std::uint64_t track, AssetRef asset)         { impl->fromOutside ([&] (Player& p) { p.replaceAsset (track, std::move (asset)); }); }
void Engine::loadSample (int slot, AssetRef asset, double beats)        { impl->fromOutside ([&] (Player& p) { p.loadSample (slot, std::move (asset), beats); }); }
bool Engine::send (const Command& command)                              { return impl->fromOutside ([&] (Player& p) { return p.send (command); }); }
bool Engine::nextEvent (Event& event)                                   { return impl->fromOutside ([&] (Player& p) { return p.nextEvent (event); }); }
Frame Engine::guard() const                                             { return impl->player.guard(); }
void Engine::collect()                                                  { impl->fromOutside ([] (Player& p) { p.collect(); }); }
Snapshot Engine::snapshot() const                                       { return impl->published.read(); }
void Engine::render (const Output& out) noexcept                        { impl->render (out); }
void Engine::publishSnapshot (std::uint64_t time, float load) noexcept  { impl->publish (time, load); }
Frame Engine::position() const noexcept                                 { return impl->player.position(); }

void Engine::seek (Frame frame) noexcept
{
    impl->player.seek (frame);
    impl->mixer.reset();
}
}
