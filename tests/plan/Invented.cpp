#include "Invented.h"
#include "plan/Notation.h"
#include "plan/compile/Splice.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

namespace spritz::plan::test
{
namespace
{
class Silence : public PcmAsset
{
public:
    Silence (Frame l, int s) : length (l), count (s) {}
    Frame frames() const override               { return length; }
    int stems() const override                  { return count; }
    bool read (int, Frame, std::span<float> l, std::span<float> r) const noexcept override
    {
        std::fill (l.begin(), l.end(), 0.0f);
        std::fill (r.begin(), r.end(), 0.0f);
        return true;
    }

private:
    Frame length;
    int count;
};
}

TrackRef invent (const Sketch& s)
{
    auto analysis = std::make_shared<TrackAnalysis>();
    auto& a = *analysis;
    a.grid = BeatGrid::steady (s.firstDownbeat, s.bpm);
    a.gridConfidence = 0.95f;
    a.key = Key::parse (s.key);
    a.keyConfidence = 0.9f;
    a.loudness = a.integratedLoudness = s.loudness;
    a.truePeak = -1;
    a.bars = s.bars;
    a.audibleStart = 0.05;
    a.audibleEnd = a.grid.secondsAt (s.bars * 4) + 0.5;
    a.seconds = a.audibleEnd + 1;
    a.vocals = s.vocals;

    using Kind = Section::Kind;
    const int middle = s.bars / 2;
    const auto section = [&] (Kind kind, int from, int to, bool drums, bool bass) { if (to > from) a.sections.push_back ({ kind, from, to - from, 5, drums, bass, false, 0.9f }); };
    section (Kind::intro, 0, 16, true, true);
    section (Kind::drop, 16, middle - 8, true, true);
    section (Kind::breakdown, middle - 8, middle + 8, false, false);
    section (Kind::drop, middle + 8, s.bars - 16, true, true);
    section (Kind::outro, s.bars - 16, s.bars, true, true);
    for (int bar = 0; bar < s.bars; bar += 8) a.phrases.push_back (bar);

    Track track;
    track.id = s.id;
    track.title = "Track " + std::to_string (s.id);
    track.seconds = a.seconds;
    track.hasStems = s.hasStems;
    track.analysis = std::move (analysis);
    return std::make_shared<const Track> (std::move (track));
}

Shelf::Shelf (std::initializer_list<Sketch> sketches)       { for (const auto& s : sketches) add (s); }
void Shelf::add (const Sketch& s)                           { tracks[s.id] = invent (s); }

TrackRef Shelf::find (TrackId id) const
{
    const auto found = tracks.find (id);
    return found == tracks.end() ? nullptr : found->second;
}

AssetRef silence (Frame frames, int stems)                  { return std::make_shared<const Silence> (frames, stems); }

SetPlan pairOf (std::string style, double atBar, double bars, double switchBar, const TrackSource& tracks, double inBar)
{
    SetPlan plan;
    Item a, b;
    a.id = 1; a.track = 1;
    b.id = 2; b.track = 2;
    plan.items = { a, b };

    Mix mix;
    mix.id = 3; mix.from = 1; mix.to = 2;
    mix.atBar = atBar; mix.inBar = inBar; mix.bars = bars; mix.switchBar = switchBar;
    mix.style = std::move (style);
    plan.mixes = { mix };
    plan.nextId = 4;

    const auto written = applyStyle (plan.mixes[0], plan, tracks);
    INFO ((written ? std::string() : written.error().message));
    REQUIRE (written);
    return plan;
}

CompileOptions withSound()
{
    static const auto sound = silence (44100 * 600);
    CompileOptions o;
    o.asset = [] (TrackId) { return sound; };
    o.sample = [] (std::string_view name) { return name == "nothing" ? nullptr : silence (44100); };
    return o;
}

CompileOptions editedAt (const Compiled& playing, Frame validFrom)
{
    auto o = withSound();
    o.current = playing.plan;
    o.currentTimeline = playing.timeline;
    o.validFrom = validFrom / engine::quantum * engine::quantum;
    o.revision = playing.plan->revision + 1;
    return o;
}

Compiled compiled (const SetPlan& plan, const TrackSource& tracks, const CompileOptions& options)
{
    auto result = compile (plan, tracks, options);
    INFO ((result ? std::string() : result.error().message));
    REQUIRE (result);
    return *result;
}

std::string all (const std::vector<std::string>& notices)
{
    std::string text;
    for (const auto& n : notices) text += n + "\n";
    return text;
}

const engine::Lane* laneOn (const engine::CompiledPlan& plan, int deck, std::string_view name)
{
    auto id = findParam (name).value();
    id.scope = (std::uint8_t) deck;
    const auto found = std::find_if (plan.lanes.begin(), plan.lanes.end(), [id] (auto& l) { return l.id == id; });
    return found == plan.lanes.end() ? nullptr : &*found;
}

double valueOn (const Compiled& c, int deck, std::string_view name, Frame frame)
{
    const auto* lane = laneOn (*c.plan, deck, name);
    return lane != nullptr ? laneValueAt (lane->points, frame) : findLaneInfo (name)->defaultValue;
}

std::optional<double> beatOn (const Compiled& c, int deck, const TrackSource& tracks, double setBeat)
{
    const double frame = c.plan->tempo.frameAt (setBeat);
    for (const auto& s : c.plan->decks[(std::size_t) deck])
        if (frame >= (double) s.start && frame < (double) s.end)
            return tracks.find ((TrackId) s.track)->analysis->grid.beatAt (sourceFrameAt (s, c.plan->tempo, frame) / c.plan->tempo.sampleRate());

    return {};
}
}
