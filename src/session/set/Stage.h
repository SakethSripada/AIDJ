#pragma once

#include "engine/Engine.h"
#include "plan/Compile.h"
#include <deque>
#include <functional>
#include <mutex>
#include <optional>

namespace spritz::session
{
/** Brings plans to the engine that plays them, in time. Knows which one it is playing, where in it the music is,
    and what can't be changed any more. One thread at a time. */
class Stage
{
public:
    struct Setup
    {
        const TrackSource& tracks;
        std::function<AssetRef (TrackId)> asset;            // null if it isn't in memory
        std::function<AssetRef (std::string_view)> sample;
    };

    Stage (engine::Engine&, Setup);

    /** From launch() to stop(). */
    bool isRunning() const                      { return running; }

    /** Where the set is, in its frames. It stands still while it is frozen, whatever the engine does. */
    Frame now() const;
    double beatAt (Frame) const;
    void freeze();
    bool isFrozen() const                       { return frozenAt.has_value(); }

    /** Nothing before this can be changed. A compiled plan applies from a little earlier, which is the time there
        is for compiling it. */
    Frame fence() const;

    /** Works a plan out as it would be played from here. Before the set runs, that is only its timeline. */
    Result<plan::Compiled> prepare (const plan::SetPlan&) const;

    /** The same, and hands it to the engine if the set is running. */
    Result<plan::Compiled> play (const plan::SetPlan&);

    /** Begins at a frame, or as soon as possible. The first item goes on a deck that already plays its track, from
        exactly there, if one is given. The set then has this tempo. */
    struct Continuation { int deck = 0; double bpm = 120; };
    Result<plan::Compiled> launch (const plan::SetPlan&, Frame at, std::optional<Continuation> = {});
    /** The earliest frame for a launch. */
    Frame soonest() const;

    /** Lets the music end within some seconds. */
    void stop (double fadeSeconds);

    /** True if the plan has to be played once more, since the last one came too late. */
    bool handle (const engine::Event&);

    /** The library, but a track that is heard keeps the grid it began with, whatever is corrected meanwhile. */
    const TrackSource& tracks() const           { return steady; }

private:
    /** The library, except that a track keeps its grid while it is heard. */
    class SteadyTracks final : public TrackSource
    {
    public:
        explicit SteadyTracks (const TrackSource& s) : source (s) {}
        TrackRef find (TrackId) const override;
        void pin (std::vector<TrackRef>);

    private:
        const TrackSource& source;
        mutable std::mutex mutex;
        std::vector<TrackRef> pinned;
    };

    struct Sent
    {
        std::shared_ptr<const engine::CompiledPlan> plan;
        std::shared_ptr<const plan::Timeline> timeline;
    };

    engine::Engine& engine;
    const Setup setup;
    SteadyTracks steady;
    bool running = false;
    Frame anchor = 0;                           // where the first item began
    std::optional<Frame> frozenAt;
    std::deque<Sent> sent;                      // the last is the one to build on
    std::uint64_t lastNumber = 0;
    double lead = 0;                            // seconds that compiling may take

    Result<plan::Compiled> compile (const plan::SetPlan&, double leadSeconds) const;
    Frame validFrom (double leadSeconds) const;
    Frame roomFrom (double leadSeconds) const;
    bool isInTime (Frame) const;
    void send (plan::Compiled&);
};
}
