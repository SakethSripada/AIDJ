#pragma once

#include "Allocations.h"
#include "engine/mixer/Mixer.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <numbers>
#include <utility>
#include <vector>

/** Runs a mixer the way the engine does, with parameters that glide as the table says. */
namespace spritz::engine::test
{
struct Stereo
{
    std::array<std::vector<float>, 2> channels;

    std::size_t size() const                            { return channels[0].size(); }
    std::vector<float>& left()                          { return channels[0]; }
    const std::vector<float>& left() const              { return channels[0]; }
};

/** The sound of one deck at a frame of the set, for a stem and a channel. */
using Source = std::function<float (Frame, int stem, int channel)>;

inline Source sine (double hz, float level = 0.5f, double rate = 44100)
{
    return [=] (Frame n, int, int) { return level * (float) std::sin (2 * std::numbers::pi * std::fmod (hz * (double) n / rate, 1.0)); };
}

class MixerRig
{
public:
    explicit MixerRig (double sampleRate = 44100, int decks = 2) : rate (sampleRate), mixer (Config { .sampleRate = sampleRate, .decks = decks })
    {
        for (int d = 0; d < maxDecks; ++d)
            for (int i = 0; i < numDeckParams; ++i)
                snap ({ (std::uint8_t) d, (std::uint8_t) i }, deckParameters()[(std::size_t) i].defaultValue);

        for (int i = 0; i < numMasterParams; ++i)
            snap ({ ParamId::masterScope, (std::uint8_t) i }, masterParameters()[(std::size_t) i].defaultValue);
    }

    void play (int deck, Source s, bool hasStems = false)       { decks[(std::size_t) deck] = { std::move (s), hasStems }; }
    void stop (int deck)                                        { decks[(std::size_t) deck] = {}; }

    void snap (ParamId id, float value)
    {
        ramp (id) = { value, value };
        goals.erase ({ id.scope, id.index });
    }

    /** Glides, like the engine does when a hand or a plan makes a step. */
    void set (ParamId id, float value)                          { set (id, value, infoFor (id).glideSeconds); }
    void set (ParamId id, float value, double seconds)
    {
        const auto quanta = std::max (1, (int) std::lround (seconds * rate / quantum));
        goals[{ id.scope, id.index }] = { value, quanta };
    }

    void advance (Frame frames)
    {
        for (Frame done = 0; done < frames; done += quantum)
        {
            prepareQuantum();
            render();
        }
    }

    void advanceBeats (double beats)                            { advance ((Frame) std::llround (beats * framesPerBeat())); }
    double framesPerBeat() const                                { return rate * 60 / bpm; }

    /** Takes what has been heard since the last call. */
    Stereo takeMaster()                                         { return std::exchange (master, {}); }
    Stereo takeCue()                                            { return std::exchange (cue, {}); }
    Stereo takeBooth()                                          { return std::exchange (booth, {}); }
    Stereo takeDeck (int d)                                     { return std::exchange (deckOutputs[(std::size_t) d], {}); }

    void prepareQuantum()
    {
        for (auto& p : params.decks) for (auto& r : p) r.start = r.end;
        for (auto& r : params.master) r.start = r.end;

        for (auto g = goals.begin(); g != goals.end();)
        {
            auto& r = ramp ({ (std::uint8_t) g->first.first, (std::uint8_t) g->first.second });
            auto& [value, quanta] = g->second;
            r.end = quanta == 1 ? value : r.start + (value - r.start) / (float) quanta;
            g = --quanta == 0 ? goals.erase (g) : std::next (g);
        }

        for (std::size_t d = 0; d < decks.size(); ++d)
        {
            sounds[d].isSilent = decks[d].source == nullptr;
            sounds[d].hasStems = decks[d].hasStems;
            if (sounds[d].isSilent) continue;

            for (int s = 0; s < (decks[d].hasStems ? numStems : 1); ++s)
                for (int c = 0; c < 2; ++c)
                    for (int n = 0; n < quantum; ++n)
                        sounds[d].stems[(std::size_t) s].channels[(std::size_t) c][(std::size_t) n] = decks[d].source (frame + n, s, c);
        }
    }

    void render()
    {
        std::array<std::array<float, quantum>, 6> buffers;
        std::array<std::array<std::array<float, quantum>, 2>, maxDecks> each;
        Output out;
        out.master = { buffers[0].data(), buffers[1].data() };
        out.cue = { buffers[2].data(), buffers[3].data() };
        out.booth = { buffers[4].data(), buffers[5].data() };
        for (std::size_t d = 0; d < each.size(); ++d) out.decks[d] = { each[d][0].data(), each[d][1].data() };

        if (mic)
        {
            for (int n = 0; n < quantum; ++n) micBuffer[(std::size_t) n] = mic (frame + n, 0, 0);
            out.mic = { micBuffer.data(), nullptr };
        }

        allocations += spritz::test::allocationsIn ([&] { mixer.process (sounds, params, { frame, beat, 1 / framesPerBeat() }, out); });
        frame += quantum;
        beat += quantum / framesPerBeat();
        if (! isKeeping) return;

        for (std::size_t c = 0; c < 2; ++c)
        {
            master.channels[c].insert (master.channels[c].end(), buffers[c].begin(), buffers[c].end());
            cue.channels[c].insert (cue.channels[c].end(), buffers[2 + c].begin(), buffers[2 + c].end());
            booth.channels[c].insert (booth.channels[c].end(), buffers[4 + c].begin(), buffers[4 + c].end());
            for (std::size_t d = 0; d < 2; ++d)
                deckOutputs[d].channels[c].insert (deckOutputs[d].channels[c].end(), each[d][c].begin(), each[d][c].end());
        }
    }

    double rate;
    Mixer mixer;
    double bpm = 120, beat = 0;
    Frame frame = 0;
    Source mic;
    int allocations = 0;
    bool isKeeping = true;

private:
    struct Deck { Source source; bool hasStems = false; };
    struct Goal { float value; int quanta; };

    ParamBlock::Ramp& ramp (ParamId id)                         { return id.isMaster() ? params.master[id.index] : params.decks[id.scope][id.index]; }

    std::array<Deck, maxDecks> decks;
    std::array<DeckSound, maxDecks> sounds;
    ParamBlock params;
    std::map<std::pair<int, int>, Goal> goals;
    std::array<float, quantum> micBuffer {};
    Stereo master, cue, booth;
    std::array<Stereo, 2> deckOutputs;
};
}
