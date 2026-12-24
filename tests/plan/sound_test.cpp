#include "Invented.h"
#include "engine/Renderer.h"
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

/** Plans as the engine plays them. */
namespace aidj::plan::test
{
namespace
{
/** A short burst on every beat of a grid. */
class Clicks : public PcmAsset
{
public:
    explicit Clicks (BeatGrid g) : grid (std::move (g)) {}
    Frame frames() const override           { return 44100 * 300; }
    int stems() const override              { return 1; }

    bool read (int, Frame start, std::span<float> l, std::span<float> r) const noexcept override
    {
        for (std::size_t i = 0; i < l.size(); ++i)
        {
            const double seconds = (double) (start + (Frame) i) / 44100, beat = std::floor (grid.beatAt (seconds) + 1.0e-6);
            const double since = seconds - grid.secondsAt (beat);
            l[i] = r[i] = since >= 0 && since < 0.01 ? (float) (0.5 * std::exp (-since * 500) * std::cos (since * 9000)) : 0.0f;
        }
        return true;
    }

private:
    BeatGrid grid;
};

/** One note without an end. */
class Note : public PcmAsset
{
public:
    Frame frames() const override           { return 44100 * 300; }
    int stems() const override              { return 1; }

    bool read (int, Frame start, std::span<float> l, std::span<float> r) const noexcept override
    {
        for (std::size_t i = 0; i < l.size(); ++i) l[i] = r[i] = 0.3f * (float) std::sin ((double) (start + (Frame) i) * 0.05);
        return true;
    }
};

Shelf plainPair()
{
    return { { .id = 1, .bpm = 120, .hasStems = false, .firstDownbeat = 0.31 }, { .id = 2, .bpm = 123, .hasStems = false, .firstDownbeat = 0.77 } };
}

CompileOptions withClicks (const Shelf& shelf)
{
    // The same sound each time it is asked for, as a cache would give it.
    const std::array<AssetRef, 2> sounds { std::make_shared<const Clicks> (shelf.find (1)->analysis->grid), std::make_shared<const Clicks> (shelf.find (2)->analysis->grid) };
    CompileOptions o;
    o.asset = [sounds] (TrackId id) { return sounds[(std::size_t) id - 1]; };
    return o;
}

/** Where the middle of the energy of a click near a frame is; -1 if nothing is heard there. */
double clickNear (const std::vector<float>& x, Frame at)
{
    double energy = 0, moment = 0;
    for (Frame i = std::max<Frame> (0, at - 1500); i < std::min<Frame> ((Frame) x.size(), at + 1500); ++i)
    {
        const double e = (double) x[(std::size_t) i] * x[(std::size_t) i];
        energy += e;
        moment += e * (double) i;
    }
    return energy > 0.01 ? moment / energy : -1;
}
}

TEST_CASE ("the engine puts both beats of a mix on the beat of the set", "[plan][sound]")
{
    const auto shelf = plainPair();
    const auto c = compiled (pairOf ("", 8, 8, 4, shelf), shelf, withClicks (shelf));

    engine::RenderRequest request;
    request.plan = c.plan;
    request.to = c.timeline->mixes[0].end + 44100;
    request.withDecks = true;
    const auto sound = engine::render (request);

    for (double beat = 34; beat < 62; ++beat)
    {
        const auto expected = (Frame) c.plan->tempo.frameAt (beat);
        const double a = clickNear (sound.decks[0][0], expected), b = clickNear (sound.decks[1][0], expected);
        INFO ("beat " << beat);
        CHECK (std::abs (a - (double) expected) < 130);         // 3 ms
        CHECK (std::abs (b - (double) expected) < 130);
    }

    // The old track is silent after the mix, and the new one goes on alone.
    const auto after = (Frame) c.plan->tempo.frameAt (65);
    CHECK (clickNear (sound.decks[0][0], after) < 0);
    CHECK (clickNear (sound.decks[1][0], after) > 0);
}

TEST_CASE ("an edit of the future can't be heard at the fence", "[plan][sound]")
{
    const auto shelf = plainPair();
    auto plan = pairOf ("", 8, 8, 4, shelf);
    plan.mixes[0].tempo = Curve { 120, {} };
    const auto sound = withClicks (shelf);
    const auto first = compiled (plan, shelf, sound);

    auto options = sound;
    options.current = first.plan;
    options.currentTimeline = first.timeline;
    options.validFrom = (Frame) first.plan->tempo.frameAt (36) / 64 * 64;
    options.revision = 1;
    plan.mixes[0].bars = 12;
    const auto second = compiled (plan, shelf, options);

    const auto play = [&] (bool isEdited)
    {
        engine::Engine engine;
        engine.publish (first.plan);
        std::array<float, engine::quantum> left {}, right {};
        engine::Output out;
        out.master = { left.data(), right.data() };
        std::vector<float> heard;

        while (engine.position() < (Frame) first.plan->tempo.frameAt (46))
        {
            if (isEdited && engine.position() == 44100 * 17 / 64 * 64) engine.publish (second.plan);
            engine.render (out);
            heard.insert (heard.end(), left.begin(), left.end());
        }

        engine::Event event;
        while (engine.nextEvent (event)) CHECK (event.kind != engine::Event::Kind::planTooLate);
        return heard;
    };

    // The mix is longer now, which nobody can know before its old end.
    const auto unedited = play (false), edited = play (true);
    CHECK (std::any_of (unedited.begin(), unedited.end(), [] (float x) { return std::abs (x) > 0.1f; }));
    REQUIRE (unedited.size() == edited.size());

    float largest = 0;
    std::size_t where = unedited.size();
    for (std::size_t i = 0; i < unedited.size(); ++i)
    {
        const float d = std::abs (unedited[i] - edited[i]);
        if (d > 0 && where == unedited.size()) where = i;
        largest = std::max (largest, d);
    }
    INFO ("first difference at beat " << first.plan->tempo.beatAt ((double) where) << ", fence at " << first.plan->tempo.beatAt ((double) options.validFrom));
    CHECK (largest == 0);
}

TEST_CASE ("a brake grips without a hole or a click", "[plan][sound]")
{
    const auto shelf = plainPair();
    CompileOptions options;
    options.asset = [note = std::make_shared<const Note>()] (TrackId) { return note; };
    const auto c = compiled (pairOf ("brake", 8, 2, 2, shelf), shelf, options);
    REQUIRE (c.plan->decks[0].size() == 2);
    const Frame joint = c.plan->decks[0][1].start;

    engine::RenderRequest request;
    request.plan = c.plan;
    request.to = joint + 44100;
    request.withDecks = true;
    const auto sound = engine::render (request);
    const auto& x = sound.decks[0][0];

    const auto level = [&] (Frame from)
    {
        double sum = 0;
        for (Frame i = from; i < from + 441; ++i) sum += (double) x[(std::size_t) i] * x[(std::size_t) i];
        return std::sqrt (sum / 441);
    };

    const double usual = level (joint - 22050);
    for (Frame at = joint - 2205; at < joint + 4410; at += 110)
    {
        INFO ((double) (at - joint) / 44.1 << " ms from where it grips");
        CHECK (level (at) > 0.7 * usual);
        CHECK (level (at) < 1.4 * usual);
    }

    // A sine never moves faster than its own steepest place; a click would.
    float steepest = 0;
    for (Frame i = joint - 2205; i < joint + 4410; ++i) steepest = std::max (steepest, std::abs (x[(std::size_t) i] - x[(std::size_t) i - 1]));
    CHECK (steepest < 0.05 * 1.5 * std::sqrt (2.0) * usual);
}
}
