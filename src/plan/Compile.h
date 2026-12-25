#pragma once

#include "base/Result.h"
#include "engine/CompiledPlan.h"
#include "plan/SetPlan.h"
#include <functional>

namespace spritz::plan
{
/** Where everything in a plan ends up. Made together with the engine's version, and enough by itself to
    draw a plan or talk about it, also before any sound is loaded. */
struct Timeline
{
    struct Place
    {
        int id = 0;                             // of the item or layer
        TrackId track = 0;
        int deck = 0;
        bool isLayer = false;
        double startBeat = 0, endBeat = 0;      // of the set
        Frame start = 0, end = 0;

        /** Set beat to beat of the track, straight between points; jumps have two points at one set beat. */
        struct Point { double setBeat, trackBeat; };
        std::vector<Point> path;

        double trackBeatAt (double setBeat) const;
    };

    struct MixPlace { int id = 0; double startBeat = 0, switchBeat = 0, endBeat = 0; Frame start = 0, switchFrame = 0, end = 0; };

    TempoMap tempo;
    std::vector<Place> places;                  // in order of their starts
    std::vector<MixPlace> mixes;
    double endBeat = 0;
    Frame end = 0;

    const Place* find (int id) const;
    const MixPlace* findMix (int id) const;
};

struct CompileOptions
{
    double sampleRate = 44100;
    Frame start = 0;                            // of the set: where the first item begins
    std::uint64_t revision = 0;
    Frame validFrom = 0;
    int decks = engine::maxDecks;

    /** The sound of a track, or null if it isn't in memory. What starts within the next seconds has to be. */
    std::function<AssetRef (TrackId)> asset;
    std::function<AssetRef (std::string_view)> sample;

    /** Decks that hands have taken from the plan; nothing new is put on them. */
    std::uint32_t takenDecks = 0;

    /** What is playing now. Its items keep their decks and their segment ids. */
    std::shared_ptr<const engine::CompiledPlan> current;
    std::shared_ptr<const Timeline> currentTimeline;
};

struct Compiled
{
    std::shared_ptr<const engine::CompiledPlan> plan;
    std::shared_ptr<const Timeline> timeline;
    std::vector<std::string> notices;           // worked, but worth knowing: "i9 has no phrase start at 161"
    std::vector<TrackId> notLoaded;             // left out of the plan because the sound isn't there yet
};

/** Works without any assets too; then only the timeline is of use. Errors name the item or mix. */
Result<Compiled> compile (const SetPlan&, const TrackSource&, const CompileOptions&);
}
