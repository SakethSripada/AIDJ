#include "Sounds.h"
#include "plan/compile/Splice.h"
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <numbers>

/** Many things at once: layers, loops, skips and other ways of counting beats, through the engine. */
namespace spritz::plan::test
{
using Catch::Approx;

namespace
{
Shelf shelfOfClicks()
{
    return { { .id = 1, .bpm = 174, .hasStems = false, .firstDownbeat = 0.31 }, { .id = 2, .bpm = 86, .hasStems = false, .firstDownbeat = 0.77 },
             { .id = 3, .bpm = 176, .hasStems = false, .firstDownbeat = 1.13 }, { .id = 4, .bpm = 170, .hasStems = false, .firstDownbeat = 0.02 } };
}

CompileOptions withClicks (const Shelf& shelf)
{
    return playing ([] (const Track& t) { return clicks (t.analysis->grid); }, shelf, { 1, 2, 3, 4 });
}

/** Every click of a deck is on a beat of the set, `every` beats apart, and none is missing. */
void checkClicks (const Compiled& c, const engine::RenderResult& sound, int id, double every)
{
    const auto& place = *c.timeline->find (id);
    const auto& x = sound.decks.at ((std::size_t) place.deck)[0];
    REQUIRE (! x.empty());

    for (double beat = place.startBeat + 1; beat < place.endBeat - 0.5; ++beat)
    {
        const auto expected = (Frame) c.plan->tempo.frameAt (beat);
        if (expected + 2000 > (Frame) x.size()) break;
        INFO ("id " << id << ", beat " << beat << " of the set");
        const double heard = clickNear (x, expected);

        if (std::abs (std::remainder (beat - place.startBeat, every)) < 0.01) CHECK (std::abs (heard - (double) expected) < 130);     // 3 ms
        else CHECK (heard < 0);
    }
}
}

TEST_CASE ("four tracks at once stay on one beat, through loops, skips and half time", "[plan][sound][mashup]")
{
    const auto shelf = shelfOfClicks();
    auto plan = pairOf ("", 24, 8, 4, shelf);
    plan.items[0].loops = { { 4, 2, 3 }, { 10, 0.5, 4 } };
    plan.items[0].skips = { { 12, 16 } };
    plan.items[1].tempoRatio = 2;

    Layer a, b;
    a.id = 5; a.over = 1; a.atBar = 2; a.track = 3; a.inBar = 8; a.bars = 8; a.loops = { { 12, 1, 5 } };
    b.id = 6; b.over = 1; b.atBar = 5; b.track = 4; b.inBar = 3; b.bars = 30;
    plan.layers = { a, b };

    const auto c = compiled (plan, shelf, withClicks (shelf));
    const auto sound = rendered (c, 0, c.timeline->mixes[0].end + 4 * 44100);

    // 24 bars, 4 more of the first loop, 1.5 of the second, and 4 that were skipped.
    CHECK (c.timeline->mixes[0].startBeat == Approx ((24 + 4 + 1.5 - 4) * 4));
    // Bar 6 of the track comes for the last time in the third round.
    CHECK (c.timeline->find (6)->startBeat == Approx ((5 + 4) * 4));
    CHECK (c.timeline->find (5)->endBeat - c.timeline->find (5)->startBeat == Approx ((8 + 4) * 4));

    checkClicks (c, sound, 1, 1);
    checkClicks (c, sound, 2, 2);
    checkClicks (c, sound, 5, 1);
    checkClicks (c, sound, 6, 1);

    std::vector<int> decks;
    for (const auto& p : c.timeline->places) decks.push_back (p.deck);
    std::sort (decks.begin(), decks.end());
    CHECK (decks == std::vector { 0, 1, 2, 3 });
}

TEST_CASE ("double time and a glide of the tempo keep every beat", "[plan][sound][mashup]")
{
    const auto shelf = shelfOfClicks();
    auto plan = pairOf ("", 8, 8, 4, shelf);
    plan.items[0].tempoRatio = 0.5;             // 174 counts as 87
    plan.mixes[0].tempo = Curve { 87, { { 0, 8, 96, Curve::Shape::smooth } } };

    const auto c = compiled (plan, shelf, withClicks (shelf));
    const auto sound = rendered (c, 0, c.timeline->mixes[0].end + 4 * 44100);
    CHECK (c.plan->tempo.bpmAt ((double) c.timeline->mixes[0].end) == Approx (96).margin (0.01));
    CHECK (c.timeline->mixes[0].startBeat == Approx (16));
    checkClicks (c, sound, 1, 0.5);
    checkClicks (c, sound, 2, 1);
}

TEST_CASE ("a mashup hears the voice of one track over the rest of another", "[plan][sound][mashup]")
{
    const Shelf shelf { { .id = 1, .bpm = 124 }, { .id = 2, .bpm = 126 }, { .id = 3, .bpm = 122 } };
    const auto options = playing ([] (const Track& t) { return band (t.analysis->grid, 540 - 120 * (int) t.id); }, shelf, { 1, 2, 3 });
    SetPlan plan;
    Item item; item.id = 1; item.track = 1; item.outBar = 32;
    item.lanes = { { "vocals", { 1, { { 8, 8, 0, Curve::Shape::jump }, { 24, 24, 1, Curve::Shape::jump } } } } };
    plan.items = { item };

    Layer voice, drums;
    voice.id = 2; voice.over = 1; voice.atBar = 8; voice.track = 2; voice.inBar = 16; voice.bars = 16; voice.stems = maskOf (Stem::vocals); voice.gainDb = 2;
    drums.id = 3; drums.over = 1; drums.atBar = 12; drums.track = 3; drums.inBar = 16; drums.bars = 8; drums.stems = maskOf (Stem::drums);
    plan.layers = { voice, drums };

    const auto c = compiled (plan, shelf, options);
    const auto sound = rendered (c, 0, c.timeline->end);

    /** The level of a sine in what a deck plays, between two beats of the set. */
    const auto tone = [&] (int id, int period, double from, double to)
    {
        const auto& x = sound.decks[(std::size_t) c.timeline->find (id)->deck][0];
        double re = 0, im = 0;
        const auto a = (Frame) c.plan->tempo.frameAt (from), b = (Frame) c.plan->tempo.frameAt (to);
        for (Frame i = a; i < b; ++i)
        {
            const double phase = 2 * std::numbers::pi * (double) (i % period) / period;
            re += x[(std::size_t) i] * std::cos (phase);
            im += x[(std::size_t) i] * std::sin (phase);
        }
        return 2 * std::hypot (re, im) / (double) (b - a);
    };

    // The voices take turns, and only the voice of the layer is there.
    CHECK (tone (1, 140, 20, 30) == Approx (0.3).margin (0.02));
    CHECK (tone (1, 140, 40, 90) < 0.003);
    CHECK (tone (1, 140, 100, 120) == Approx (0.3).margin (0.02));
    CHECK (tone (1, 420, 40, 90) == Approx (0.3).margin (0.02));
    CHECK (tone (2, 100, 40, 90) == Approx (0.3 * std::pow (10, 0.1)).margin (0.03));
    CHECK (tone (2, 300, 40, 90) < 0.003);
    CHECK (tone (2, 150, 40, 90) < 0.003);

    // The drums alone: a click on each beat and no tune.
    CHECK (tone (3, 90, 50, 78) < 0.003);
    const auto& x = sound.decks[(std::size_t) c.timeline->find (3)->deck][0];
    for (double beat = 49; beat < 79; ++beat)
        CHECK (std::abs (clickNear (x, (Frame) c.plan->tempo.frameAt (beat)) - c.plan->tempo.frameAt (beat)) < 130);
}
}
