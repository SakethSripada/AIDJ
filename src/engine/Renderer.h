#pragma once

#include "engine/Engine.h"
#include <functional>
#include <vector>

namespace spritz::engine
{
/** Renders a part of a plan faster than real time, with the engine that plays it. */
struct RenderRequest
{
    std::shared_ptr<const CompiledPlan> plan;
    Config config {};
    Frame from = 0, to = 0;
    std::vector<Command> commands {};
    bool withDecks = false;                     // also each deck by itself, after its fader

    /** How much is rendered before `from` and thrown away, so that tails and filters are as they
        will be. Less than 0 begins with the first sound, which gives exactly the performance. */
    double preRollSeconds = 8;
};

struct RenderResult
{
    using Stereo = std::array<std::vector<float>, 2>;

    double sampleRate = 44100;
    Frame from = 0;
    Stereo master;
    std::vector<Stereo> decks;                  // empty unless asked for; silent decks are empty vectors
    std::vector<Event> events;
    bool wasCanceled = false;
    float maxLimiterReduction = 0;
};

/** `keepGoing` gets the progress from 0 to 1 and may return false to stop. */
RenderResult render (const RenderRequest&, const std::function<bool (double)>& keepGoing = {});
}
