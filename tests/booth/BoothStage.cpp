#include "BoothStage.h"
#include <algorithm>
#include <limits>

namespace spritz::booth::test
{
AssetRef soundOf (const TrackSpec& s)
{
    return s.sound != nullptr ? s.sound : engine::test::clicksAt (s.firstBeat * rate, 60 * rate / s.bpm, (Frame) (s.seconds * rate));
}

TrackRef trackOf (const TrackSpec& s)
{
    auto track = std::make_shared<Track>();
    track->id = s.id;
    track->title = "Track " + std::to_string (s.id);
    track->seconds = s.seconds;
    track->cues = s.cues;

    if (s.isAnalyzed)
    {
        auto analysis = std::make_shared<TrackAnalysis>();
        analysis->seconds = s.seconds;
        analysis->gridConfidence = 1;
        if (s.hasGrid) analysis->grid = BeatGrid::steady (s.firstBeat, s.bpm);
        track->analysis = analysis;
    }

    return track;
}

BoothStage::BoothStage (double latencySeconds)
    : booth (engine, [this] (TrackRef t, std::function<void (Result<AssetRef>)> done)
             {
                 if (holdsLoads)                     waiting.push_back ({ t, std::move (done) });
                 else if (assets.count (t->id) != 0) done (assets.at (t->id));
                 else                                done (Error { "The file is missing" });
             }, this)
{
    booth.setLatency (latencySeconds, [this] { return clockNs(); });
    booth.onTrackEdited = [this] (const Track& t) { edits.push_back (t); };
    booth.onTaken = [this] (int deck) { taken.push_back (deck); };
    runFrames (blockFrames);
}

TrackRef BoothStage::add (const TrackSpec& s)
{
    tracks[s.id] = trackOf (s);
    assets[s.id] = soundOf (s);
    return tracks[s.id];
}

TrackRef BoothStage::load (int deck, const TrackSpec& s)
{
    auto track = add (s);
    booth.load (deck, track);
    booth.tick();
    runFrames (blockFrames);
    return track;
}

void BoothStage::runFrames (Frame frames)
{
    std::array<std::array<std::array<float, engine::quantum>, 2>, engine::maxDecks> buffers;
    engine::Output out;
    for (std::size_t d = 0; d < buffers.size(); ++d) out.decks[d] = { buffers[d][0].data(), buffers[d][1].data() };

    for (Frame block = 0; block < std::max<Frame> (1, (frames + blockFrames / 2) / blockFrames); ++block)
    {
        for (Frame i = 0; i < blockFrames; i += engine::quantum)
        {
            engine.render (out);
            for (std::size_t d = 0; d < buffers.size(); ++d) sounds[d].insert (sounds[d].end(), buffers[d][0].begin(), buffers[d][0].end());
        }

        engine.publishSnapshot (clockNs(), 0);
        engine.collect();
        booth.tick();
    }
}

void BoothStage::runUntil (int d, double seconds)
{
    for (int guard = 0; guard < 100000 && this->seconds (d) < seconds; ++guard) runFrames (blockFrames);
}

engine::DeckState BoothStage::deck (int d) const        { return engine.snapshot().decks[(std::size_t) d]; }

float BoothStage::peakSince (int deck, Frame from) const
{
    float peak = 0;
    const auto& x = sounds[(std::size_t) deck];
    for (auto i = (std::size_t) std::max<Frame> (0, from); i < x.size(); ++i) peak = std::max (peak, std::abs (x[i]));
    return peak;
}

double worstDistance (const BoothStage& stage, int a, int b, Frame from)
{
    const auto first = engine::test::clicksIn (stage.sound (a), (std::size_t) from), second = engine::test::clicksIn (stage.sound (b), (std::size_t) from);
    if (first.size() < 2 || second.size() < 2) return std::numeric_limits<double>::infinity();

    double worst = 0;
    for (const double at : first)
    {
        double closest = std::numeric_limits<double>::infinity();
        for (const double other : second) closest = std::min (closest, std::abs (at - other));
        // One at either end may have its partner outside of what was rendered.
        if (closest < rate / 8 || (at > second.front() && at < second.back())) worst = std::max (worst, closest);
    }
    return worst;
}
}
