#include "EngineTests.h"
#include <algorithm>

namespace spritz::engine::test
{
namespace
{
constexpr double tau = 2 * std::numbers::pi;

AssetRef made (std::span<const std::vector<float>> parts)
{
    std::vector<RamPcm::Stereo> stems;
    for (const auto& p : parts) stems.push_back ({ p, p });
    return *RamPcm::make (stems);
}

/** The pulse that clicks are made of: round, so that it survives resampling and can be found exactly. */
double pulse (double distance)                          { return std::abs (distance) < 24 ? std::exp (-distance * distance / 40) : 0; }
}

AssetRef soundOf (Frame frames, const std::function<double (Frame)>& f)
{
    std::vector<float> x ((std::size_t) frames);
    for (Frame i = 0; i < frames; ++i) x[(std::size_t) i] = (float) f (i);
    return made (std::span (&x, 1));
}

AssetRef sineAt (double hertz, double level, Frame frames)
{
    return soundOf (frames, [=] (Frame i) { return level * std::sin (tau * hertz * (double) i / rate); });
}

AssetRef clicksAt (double first, double spacing, Frame frames)
{
    std::vector<float> x ((std::size_t) frames);

    for (double at = first; at < (double) frames + 24; at += spacing)
        for (Frame i = std::max<Frame> (0, (Frame) at - 24); i < std::min (frames, (Frame) at + 25); ++i)
            x[(std::size_t) i] = (float) (0.8 * pulse ((double) i - at));

    return made (std::span (&x, 1));
}

AssetRef musicAt (double bpm, Frame frames, int stems)
{
    std::array<std::vector<float>, 4> parts;
    for (auto& p : parts) p.resize ((std::size_t) frames);
    const double beat = 60 / bpm;
    std::uint32_t noise = 1;

    for (Frame i = 0; i < frames; ++i)
    {
        const double t = (double) i / rate, inBeat = std::fmod (t, beat), inHalf = std::fmod (t + beat / 2, beat);
        const auto n = (std::size_t) i;
        noise = noise * 1664525u + 1013904223u;
        const double hiss = (double) noise / 4294967296.0 - 0.5;
        parts[0][n] = (float) (0.35 * std::exp (-inBeat * 18) * std::sin (tau * (45 * inBeat - 9 * std::exp (-inBeat * 30))) + 0.12 * hiss * std::exp (-inHalf * 60));
        parts[1][n] = (float) (0.15 * std::sin (tau * 55 * t) * (1 - std::exp (-inBeat * 12)));
        parts[2][n] = (float) (0.05 * (std::sin (tau * 220 * t) + std::sin (tau * 261.63 * t) + std::sin (tau * 329.63 * t)));
        parts[3][n] = (float) (0.05 * std::sin (tau * 440 * t + 3 * std::sin (tau * 5 * t)));
    }

    if (stems == 4) return made (parts);
    for (std::size_t s = 1; s < 4; ++s)
        for (std::size_t i = 0; i < parts[0].size(); ++i) parts[0][i] += parts[s][i];
    return made (std::span (parts).first (1));
}

std::shared_ptr<CompiledPlan> planOf (std::vector<PlannedTrack> tracks, std::vector<TempoMap::Point> tempo)
{
    auto plan = std::make_shared<CompiledPlan>();
    plan->tempo = *TempoMap::make (tempo, rate);
    plan->decks.resize ((std::size_t) maxDecks);

    for (auto& t : tracks)
    {
        const double perBeat = 60 * rate / t.trackBpm, source = t.trackBeat * perBeat;
        Segment s;
        s.id = t.id;
        s.track = t.id;
        s.asset = t.asset;
        s.start = (Frame) std::llround (plan->tempo.frameAt (t.startBeat));
        s.end = (Frame) std::llround (plan->tempo.frameAt (t.endBeat));
        s.anchors = { { t.startBeat, 0 }, { t.endBeat, (t.endBeat - t.startBeat) * perBeat } };
        s.tape = t.tape.empty() ? std::vector<TapeSpan> { { 0, source, (t.endBeat - t.startBeat) * perBeat } } : t.tape;
        s.pitch = t.pitch;
        s.grid = BeatGrid::steady (0, t.trackBpm);
        plan->decks[(std::size_t) t.deck].push_back (std::move (s));
    }

    for (auto& deck : plan->decks)
        std::sort (deck.begin(), deck.end(), [] (const Segment& a, const Segment& b) { return a.start < b.start; });
    return plan;
}

void Stage::run (Frame frames)
{
    for (Frame done = 0; done < frames; done += quantum)
    {
        player.receive (nullptr);
        MixerTime when;
        player.render (sounds, params, when, nullptr);

        for (std::size_t d = 0; d < decks.size(); ++d)
        {
            const auto at = decks[d].size();
            decks[d].resize (at + quantum);
            if (sounds[d].isSilent) continue;
            for (const auto& stem : sounds[d].stems)
                for (std::size_t i = 0; i < (std::size_t) quantum; ++i) decks[d][at + i] += stem.channels[0][i];
        }
    }
}

DeckState Stage::state (int deck) const
{
    auto snapshot = std::make_unique<Snapshot>();
    player.describe (*snapshot);
    return snapshot->decks[(std::size_t) deck];
}

std::vector<Event> Stage::takeEvents()
{
    std::vector<Event> events;
    for (Event e; player.nextEvent (e);) events.push_back (e);
    return events;
}

int Stage::count (Event::Kind kind)
{
    int n = 0;
    for (const auto& e : takeEvents()) n += e.kind == kind ? 1 : 0;
    return n;
}

std::vector<double> clicksIn (const std::vector<float>& x, std::size_t from)
{
    std::vector<double> found;

    for (std::size_t i = std::max<std::size_t> (from, 1); i + 1 < x.size(); ++i)
    {
        if (std::abs (x[i]) < 0.25f) continue;

        // The largest sample nearby, and the top of a parabola through it and its neighbors.
        auto top = i;
        for (auto k = i; k < std::min (i + 200, x.size() - 1); ++k)
            if (std::abs (x[k]) > std::abs (x[top])) top = k;

        const double a = std::abs (x[top - 1]), b = std::abs (x[top]), c = std::abs (x[top + 1]);
        found.push_back ((double) top + 0.5 * (a - c) / (a - 2 * b + c));
        i = top + 2000;
    }

    return found;
}
}
