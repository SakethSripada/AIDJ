#pragma once

#include "engine/Renderer.h"
#include "plan/Compile.h"
#include <functional>
#include <string>
#include <vector>

/** Listens to a plan before the audience does. It renders a stretch with the engine that will play it and
    measures what can go wrong, deck by deck. A clean report means that nothing is broken, not that it is good. */
namespace spritz::critic
{
struct Finding
{
    enum class Level : std::uint8_t { fine, warning, fault };

    std::string id;                             // "beat offset", "vocal clash", "bass clash", "key clash", "loudness step" ...
    Level level = Level::fine;
    double value = 0;
    std::string text;                           // "both sing for 2.1 bars, from bar 9": for people and agents, bars from 1
    double startBar = 0, endBar = 0;            // of the mix, from 0
    std::string advice;                         // "turn out.vocals off at 9"
    bool isIntended = false;
};

/** What to listen to: a mix, or a layer and the item under it. */
struct Spot
{
    int mix = 0, layer = 0;

    constexpr Spot (int mixId = 0, int layerId = 0) : mix (mixId), layer (layerId) {}
    explicit operator bool() const              { return mix != 0 || layer != 0; }
};

struct Report
{
    int mix = 0;                                // 0 for a layer
    std::vector<Finding> findings;              // worst first; those that are fine are there too
    float score = 0;                            // 0 to 100, only for ranking versions of one mix
    std::vector<float> energyPerBar;            // 1 to 10, as rendered
    bool hasFault() const;
};

struct AuditionRequest
{
    plan::SetPlan plan;
    Spot spot;
    double barsAround = 8;
    bool keepAudio = false;
};

struct Audition
{
    Report report;
    engine::RenderResult audio;                 // empty unless kept
    std::shared_ptr<const plan::Timeline> timeline;
    double firstBar = 0;                        // of the audio, in bars of the mix or layer; negative before it
};

struct Sources
{
    const TrackSource& tracks;
    std::function<AssetRef (TrackId)> asset;    // may take its time to load
    std::function<AssetRef (std::string_view)> sample;
};

/** On a worker. `keepGoing` as for engine::render. */
Result<Audition> audition (const AuditionRequest&, const Sources&, const std::function<bool (double)>& keepGoing = {});
}
