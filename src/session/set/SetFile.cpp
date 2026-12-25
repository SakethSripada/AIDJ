#include "SetFile.h"
#include "session/audio/SoundFileWriter.h"
#include "session/set/Stage.h"
#include <algorithm>
#include <map>

namespace spritz::session
{
namespace
{
constexpr double loadAhead = 20, keepBehind = 5;            // seconds

/** The sounds that are needed around the playhead. */
class NearbySounds
{
public:
    explicit NearbySounds (const critic::Sources& s) : sources (s) {}

    AssetRef find (TrackId id) const
    {
        const auto found = loaded.find (id);
        return found == loaded.end() ? nullptr : found->second;
    }

    /** True if something was loaded or let go of. */
    Result<bool> moveTo (Frame now, double sampleRate, const plan::Timeline& timeline)
    {
        std::vector<TrackId> needed;
        for (auto& p : timeline.places)
            if ((double) p.start < (double) now + loadAhead * sampleRate && (double) p.end > (double) now - keepBehind * sampleRate) needed.push_back (p.track);

        bool hasChanged = std::erase_if (loaded, [&] (auto& x) { return std::find (needed.begin(), needed.end(), x.first) == needed.end(); }) > 0;
        for (const auto id : needed)
        {
            if (loaded.count (id) > 0) continue;
            auto asset = sources.asset (id);
            if (asset == nullptr) return Error { "the sound of t" + std::to_string (id) + " can't be loaded" };
            loaded.emplace (id, std::move (asset));
            hasChanged = true;
        }
        return hasChanged;
    }

private:
    const critic::Sources& sources;
    std::map<TrackId, AssetRef> loaded;
};
}

Status renderToFile (const plan::SetPlan& plan, const critic::Sources& sources, const engine::Config& given, const std::string& file,
                     const std::function<bool (double)>& keepGoing)
{
    if (plan.items.empty()) return Error { "the plan is empty" };

    auto config = given;
    config.isOffline = true;
    engine::Engine engine (config);
    NearbySounds sounds (sources);
    Stage stage (engine, { sources.tracks, [&] (TrackId id) { return sounds.find (id); }, sources.sample });

    const auto outline = stage.prepare (plan);
    if (! outline) return outline.error();
    if (const auto loaded = sounds.moveTo (0, config.sampleRate, *outline->timeline); ! loaded) return loaded.error();
    engine.publishSnapshot (0, 0);
    auto launched = stage.launch (plan, 0);
    if (! launched) return launched.error();

    auto timeline = launched->timeline;
    const Frame first = timeline->places.front().start, end = timeline->end;
    auto writer = SoundFileWriter::create (file, config.sampleRate);
    if (! writer) return writer.error();

    constexpr int quanta = 64;                              // rendered between two looks at everything else
    std::vector<float> left ((std::size_t) (quanta * engine::quantum)), right (left.size());

    while (engine.position() < end)
    {
        const auto from = engine.position();
        for (int i = 0; i < quanta; ++i)
        {
            engine::Output out;
            out.master = { left.data() + i * engine::quantum, right.data() + i * engine::quantum };
            engine.render (out);
        }
        engine.publishSnapshot (0, 0);

        const auto skipped = std::clamp<Frame> (first - from, 0, (Frame) left.size());
        const auto length = std::clamp<Frame> (end - from, 0, (Frame) left.size()) - skipped;
        if (length > 0)
            if (const auto done = (*writer)->write (left.data() + skipped, right.data() + skipped, (int) length); ! done) return done;

        bool mustPlay = false;
        for (engine::Event e; engine.nextEvent (e);) mustPlay = stage.handle (e) || mustPlay;
        engine.collect();

        const auto moved = sounds.moveTo (engine.position(), config.sampleRate, *timeline);
        if (! moved) return moved.error();
        if (*moved || mustPlay)
        {
            const auto played = stage.play (plan);
            if (! played) return played.error();
            timeline = played->timeline;
        }

        if (keepGoing && ! keepGoing ((double) (engine.position() - first) / (double) std::max<Frame> (1, end - first))) return Error { "canceled" };
    }

    return (*writer)->finish();
}
}
