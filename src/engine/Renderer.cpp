#include "engine/Renderer.h"
#include "engine/mixer/Mixer.h"
#include <algorithm>
#include <limits>

namespace spritz::engine
{
namespace
{
/** Before a segment can be heard, its stretcher begins to work. With this much time before the first one,
    a render does the same as an engine that has been running since the start of the set. */
constexpr double headStartSeconds = 0.25;

/** The grains of a stretcher begin at multiples of their hop, counted from the start. For a part of a set to
    be the same as in the whole, that has to be the same grid. */
constexpr Frame startGrid = 4096;

Frame firstSoundOf (const CompiledPlan& plan)
{
    Frame first = std::numeric_limits<Frame>::max();
    for (const auto& deck : plan.decks)
        for (const auto& s : deck)
            first = std::min (first, s.start);
    for (const auto& hit : plan.hits) first = std::min (first, hit.at);
    return first == std::numeric_limits<Frame>::max() ? 0 : first;
}

Frame startOf (const RenderRequest& r)
{
    const double rate = r.config.sampleRate;
    const auto wanted = r.preRollSeconds >= 0 ? r.from - (Frame) (r.preRollSeconds * rate)
                                              : std::min (r.from, firstSoundOf (*r.plan) - (Frame) (headStartSeconds * rate));
    return std::max<Frame> (0, wanted) / startGrid * startGrid;
}

bool isSilent (const RenderResult::Stereo& sound)
{
    const auto isZero = [] (float x) { return x == 0; };
    return std::all_of (sound[0].begin(), sound[0].end(), isZero) && std::all_of (sound[1].begin(), sound[1].end(), isZero);
}
}

RenderResult render (const RenderRequest& request, const std::function<bool (double)>& keepGoing)
{
    RenderResult result;
    result.sampleRate = request.config.sampleRate;
    result.from = request.from;
    if (request.plan == nullptr || request.to <= request.from) return result;

    auto config = request.config;
    config.isOffline = true;
    Engine engine (config);
    engine.publish (request.plan);
    const Frame start = startOf (request);
    engine.seek (start);

    const auto length = (std::size_t) (request.to - request.from);
    const auto numDecks = (std::size_t) (request.withDecks ? std::clamp (config.decks, 1, maxDecks) : 0);
    for (auto& channel : result.master) channel.resize (length);
    result.decks.resize (numDecks);
    for (auto& deck : result.decks)
        for (auto& channel : deck) channel.resize (length);

    std::vector<StereoBlock> blocks (numDecks + 1);
    Output out;
    for (std::size_t c = 0; c < 2; ++c)
    {
        out.master[c] = blocks.back().channels[c].data();
        for (std::size_t d = 0; d < numDecks; ++d) out.decks[d][c] = blocks[d].channels[c].data();
    }

    auto commands = request.commands;
    std::stable_sort (commands.begin(), commands.end(), [] (const Command& a, const Command& b) { return a.at < b.at; });
    auto nextCommand = commands.begin();

    // What comes out was put in this much earlier.
    const Frame latency = Mixer (config).latency();
    const Frame total = request.to + latency - start;
    const Frame reportEvery = (Frame) (0.5 * config.sampleRate) / quantum * quantum;

    for (Frame done = 0; done < total; done += quantum)
    {
        while (nextCommand != commands.end() && nextCommand->at <= engine.position() && engine.send (*nextCommand)) ++nextCommand;
        engine.render (out);

        const Frame first = start + done - latency - request.from;
        const auto from = (int) std::clamp<Frame> (-first, 0, quantum), to = (int) std::clamp<Frame> ((Frame) length - first, 0, quantum);

        if (from < to)
        {
            const auto keep = [&] (const StereoBlock& block, RenderResult::Stereo& sound)
            {
                for (std::size_t c = 0; c < 2; ++c)
                    std::copy (block.channels[c].begin() + from, block.channels[c].begin() + to, sound[c].begin() + (first + from));
            };

            keep (blocks.back(), result.master);
            for (std::size_t d = 0; d < numDecks; ++d) keep (blocks[d], result.decks[d]);
        }

        if (done % reportEvery == 0 || done + quantum >= total)
        {
            engine.publishSnapshot (0, 0);
            if (first > 0) result.maxLimiterReduction = std::max (result.maxLimiterReduction, engine.snapshot().limiterReduction);
            for (Event e; engine.nextEvent (e);) result.events.push_back (e);

            if (keepGoing && ! keepGoing ((double) done / (double) total))
            {
                result.wasCanceled = true;
                break;
            }
        }
    }

    for (auto& deck : result.decks)
        if (isSilent (deck)) deck = {};

    return result;
}
}
