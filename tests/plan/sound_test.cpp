#include "Sounds.h"
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <numbers>

/** Plans as the engine plays them. */
namespace spritz::plan::test
{
namespace
{
Shelf plainPair()
{
    return { { .id = 1, .bpm = 120, .hasStems = false, .firstDownbeat = 0.31 }, { .id = 2, .bpm = 123, .hasStems = false, .firstDownbeat = 0.77 } };
}

CompileOptions withClicks (const Shelf& shelf)
{
    return playing ([] (const Track& t) { return clicks (t.analysis->grid); }, shelf, { 1, 2 });
}
}

TEST_CASE ("the engine puts both beats of a mix on the beat of the set", "[plan][sound]")
{
    const auto shelf = plainPair();
    const auto c = compiled (pairOf ("", 8, 8, 4, shelf), shelf, withClicks (shelf));

    const auto sound = rendered (c, 0, c.timeline->mixes[0].end + 44100);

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
    const auto c = compiled (pairOf ("brake", 8, 2, 2, shelf), shelf, playing ([] (const Track&) { return note(); }, shelf, { 1, 2 }));
    REQUIRE (c.plan->decks[0].size() == 2);
    const Frame joint = c.plan->decks[0][1].start;

    const auto sound = rendered (c, 0, joint + 44100);
    const auto& x = sound.decks[0][0];

    const double usual = levelOf (x, joint - 22050, 441);
    for (Frame at = joint - 2205; at < joint + 4410; at += 110)
    {
        INFO ((double) (at - joint) / 44.1 << " ms from where it grips");
        CHECK (levelOf (x, at, 441) > 0.7 * usual);
        CHECK (levelOf (x, at, 441) < 1.4 * usual);
    }

    // A sine never moves faster than its own steepest place; a click would.
    float steepest = 0;
    for (Frame i = joint - 2205; i < joint + 4410; ++i) steepest = std::max (steepest, std::abs (x[(std::size_t) i] - x[(std::size_t) i - 1]));
    const double perFrame = 2 * std::numbers::pi / notePeriod;
    CHECK (steepest < perFrame * 1.5 * std::sqrt (2.0) * usual);
}

TEST_CASE ("no style clicks", "[plan][sound][style]")
{
    // On a lasting note there is nothing for a step to hide behind.
    for (const bool hasStems : { false, true })
        for (const auto& style : styles())
        {
            const std::vector<BeatSpan> song { { 0, 60 }, { 64, 124 } };
            const Shelf shelf { { .id = 1, .bpm = 120, .hasStems = hasStems, .vocals = song }, { .id = 2, .bpm = 123, .hasStems = hasStems, .vocals = song } };
            const double bars = std::max (style.shortestBars, std::min (4.0, style.usualBars));
            const auto c = compiled (pairOf (std::string (style.name), 8, bars, bars * style.switchAt, shelf), shelf,
                                     playing ([&] (const Track&) { return note (hasStems ? numStems : 1); }, shelf, { 1, 2 }));
            const auto sound = rendered (c, c.timeline->mixes[0].start - 4410, c.timeline->mixes[0].end + 22050);

            for (std::size_t deck = 0; deck < 2; ++deck)
            {
                const auto& x = sound.decks[deck][0];
                float sharpest = 0;
                std::size_t where = 0;
                for (std::size_t i = 2; i < x.size(); ++i)
                    if (const float bend = std::abs (x[i] - 2 * x[i - 1] + x[i - 2]); bend > sharpest) { sharpest = bend; where = i; }

                INFO (style.name << ", stems " << hasStems << ", deck " << deck << ", beat " << c.plan->tempo.beatAt ((double) where + (double) sound.from) - c.timeline->mixes[0].startBeat << " of the mix");
                CHECK (sharpest < 0.012);       // the note itself bends 0.0008, and 0.009 when it spins back
            }
        }
}
}
