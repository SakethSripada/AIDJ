#include "Invented.h"
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

namespace spritz::plan::test
{
using Catch::Approx;

namespace
{
double bpmAt (const Compiled& c, double beat)       { return c.plan->tempo.bpmAt (c.plan->tempo.frameAt (beat)); }

Compiled mixed (double from, double to, std::string style, double bars, double switchBar)
{
    const Shelf shelf { { .id = 1, .bpm = from }, { .id = 2, .bpm = to } };
    return compiled (pairOf (std::move (style), 96, bars, switchBar, shelf), shelf);
}

/** The fastest change in a stretch of the set, in parts of the tempo per bar. */
double steepest (const Compiled& c, double from, double to)
{
    double most = 0;
    for (double beat = from; beat + 4 <= to; beat += 1) most = std::max (most, std::abs (std::log (bpmAt (c, beat + 4) / bpmAt (c, beat))));
    return most;
}
}

TEST_CASE ("small differences glide by during the mix", "[plan][tempo]")
{
    const auto c = mixed (124, 126, "bass swap", 16, 8);
    CHECK (bpmAt (c, 200) == Approx (124));
    CHECK (bpmAt (c, 384) == Approx (124));
    CHECK (bpmAt (c, 448) == Approx (126));
    CHECK (bpmAt (c, 700) == Approx (126));
    CHECK (steepest (c, 0, 700) < 0.0015);
}

TEST_CASE ("tracks further apart meet in the middle and return", "[plan][tempo]")
{
    const auto c = mixed (120, 128, "bass swap", 16, 8);
    const double middle = std::sqrt (120.0 * 128.0);
    CHECK (bpmAt (c, 100) == Approx (120));
    CHECK (bpmAt (c, 384) == Approx (middle));
    CHECK (bpmAt (c, 448) == Approx (middle));
    CHECK (bpmAt (c, 640) == Approx (128));
    CHECK (steepest (c, 0, 800) < 0.0017);

    // Neither track is ever stretched by more than half of the way.
    for (double beat = 384; beat < 448; beat += 4)
    {
        CHECK (bpmAt (c, beat) / 120 < 1.04);
        CHECK (bpmAt (c, beat) / 128 > 0.96);
    }

    CHECK (all (c.notices).find ("than it was made") == std::string::npos);
}

TEST_CASE ("beyond that the tempo jumps where the tracks change", "[plan][tempo]")
{
    for (const auto* style : { "echo out", "tempo reset", "drop swap" })
    {
        INFO (style);
        const auto c = mixed (100, 128, style, 4, 4);
        const double change = c.timeline->mixes[0].switchBeat;
        CHECK (bpmAt (c, change - 0.01) == Approx (100));
        CHECK (bpmAt (c, change + 0.01) == Approx (128));
        CHECK (all (c.notices).find ("than it was made") == std::string::npos);
    }

    const auto blend = mixed (100, 128, "bass swap", 16, 8);
    CHECK (bpmAt (blend, blend.timeline->mixes[0].switchBeat + 0.01) == Approx (128));
    CHECK (all (blend.notices).find ("i2 plays 22% slower than it was made") != std::string::npos);
}

TEST_CASE ("a breakdown hides a glide of any size", "[plan][tempo]")
{
    const auto c = mixed (128, 100, "breakdown swap", 16, 8);
    CHECK (bpmAt (c, 384) == Approx (128));
    CHECK (bpmAt (c, 416) == Approx (100));
    CHECK (bpmAt (c, 400) < 118);
    CHECK (bpmAt (c, 400) > 108);
}

TEST_CASE ("a tempo written by hand is kept until the next mix", "[plan][tempo]")
{
    const Shelf shelf { { .id = 1, .bpm = 124 }, { .id = 2, .bpm = 128 } };
    auto plan = pairOf ("bass swap", 96, 16, 8, shelf);
    plan.mixes[0].tempo = Curve { 124, { { 0, 8, 126, Curve::Shape::smooth } } };
    const auto c = compiled (plan, shelf);
    CHECK (bpmAt (c, 383) == Approx (124));
    CHECK (bpmAt (c, 384 + 16) == Approx (125).margin (0.01));
    CHECK (bpmAt (c, 416) == Approx (126));
    CHECK (bpmAt (c, 800) == Approx (126));

    plan.mixes[0].tempo = Curve { 5, {} };
    CHECK (! compile (plan, shelf, withSound()));

    plan.mixes[0].tempo.reset();
    plan.startBpm = 122;
    CHECK (bpmAt (compiled (plan, shelf), 0) == Approx (122));
}

TEST_CASE ("any chain of tempos gives a sound map", "[plan][tempo]")
{
    Shelf shelf {};
    const double tempos[] = { 120, 126, 118, 174, 87, 90, 97, 128, 128.02, 140 };
    SetPlan plan;
    TrackId id = 1;

    for (const double bpm : tempos)
    {
        shelf.add ({ .id = id, .bpm = bpm });
        Item item; item.id = (int) id; item.track = id;
        plan.items.push_back (item);

        if (id > 1)
        {
            Mix mix; mix.id = 100 + (int) id; mix.from = (int) id - 1; mix.to = (int) id;
            // Entered at bar 1 and left after 17 to 33 bars: there is never enough time for anything.
            mix.atBar = 16 + 8 * (double) (id % 3); mix.bars = id % 2 == 0 ? 16 : 4; mix.switchBar = mix.bars / 2; mix.style = "bass swap";
            plan.mixes.push_back (mix);
            REQUIRE (applyStyle (plan.mixes.back(), plan, shelf));
        }

        ++id;
    }

    const auto c = compiled (plan, shelf);
    for (double beat = 0; beat < c.timeline->endBeat; beat += 1)
    {
        CHECK (bpmAt (c, beat) >= 86.9);
        CHECK (bpmAt (c, beat) <= 174.1);
    }

    for (const auto& p : c.timeline->places)
        for (double beat = p.startBeat + 0.01; beat < p.endBeat; beat += 7.3)
            REQUIRE (beatOn (c, p.deck, shelf, beat).value() == Approx (p.trackBeatAt (beat)).margin (1.0e-5));
}
}
