#include "Sounds.h"
#include "plan/Notation.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <random>

/** Plans that change while they play, as the audience hears it. */
namespace spritz::plan::test
{
namespace
{
constexpr Frame second = 44100;

Shelf crate()
{
    const std::vector<BeatSpan> song { { 0, 30 }, { 32, 62 }, { 64, 126 }, { 128, 400 } };
    return { { .id = 1, .bpm = 124, .vocals = song, .loudness = -9 }, { .id = 2, .bpm = 126, .key = "Em", .vocals = song },
             { .id = 3, .bpm = 131, .key = "F#m", .loudness = -11 }, { .id = 4, .bpm = 87, .vocals = song } };
}

/** Three tracks and a voice on top, with everything within the first minute. */
SetPlan busySet (const Shelf& shelf, std::string_view style)
{
    SetPlan plan;
    for (int i = 0; i < 3; ++i) { Item item; item.id = i + 1; item.track = i + 1; item.inBar = i == 0 ? 80 : 0; plan.items.push_back (item); }

    for (int i = 0; i < 2; ++i)
    {
        const auto* s = i == 0 ? findStyle (style) : findStyle ("short blend");
        Mix mix; mix.id = 10 + i; mix.from = i + 1; mix.to = i + 2; mix.atBar = i == 0 ? 84 : 16;
        mix.bars = std::max (s->shortestBars, std::min (8.0, s->usualBars)); mix.switchBar = mix.bars * s->switchAt; mix.style = s->name;
        plan.mixes.push_back (mix);
        REQUIRE (applyStyle (plan.mixes.back(), plan, shelf));
    }

    plan.layers = { Layer { 15, 1, 82, 4, 32, 4, maskOf (Stem::vocals), {}, 2, 0, 1, {}, {}, {} } };
    plan.nextId = 20;
    return plan;
}

void change (SetPlan& plan, const std::function<int (int)>& pick)
{
    auto& mix = plan.mixes[(std::size_t) pick (2)];
    auto& item = plan.items[(std::size_t) pick (3)];
    const auto lane = [] (std::string_view name, std::string_view curve) { return *parseLane (name, curve); };

    switch (pick (12))
    {
        case 0: mix.atBar += pick (9) - 4; break;
        case 1: mix.bars = 1 + pick (16); mix.switchBar = mix.bars / 2; break;
        case 2: mix.style = styles()[(std::size_t) pick ((int) styles().size())].name; break;
        case 3: item.loops.push_back ({ item.inBar + pick (16), 1.0 + pick (4), 1 + pick (4) }); break;
        case 4: item.skips.push_back ({ item.inBar + pick (16), (double) pick (64) }); break;
        case 5: item.gainDb = (float) pick (6) - 3; break;
        case 6: item.track = 1 + pick (4); break;
        case 7: item.semitones = pick (3) - 1; break;
        case 8: item.lanes.push_back (lane ("echo", "0% 3-9:50%")); break;
        case 9: mix.tempo = Curve { 122, { { 0, mix.bars, 128, Curve::Shape::glide } } }; break;
        case 10: plan.layers.push_back (Layer { plan.nextId++, item.id, item.inBar + pick (16), 1 + pick (4), 32, 8, maskOf (Stem::melody), {}, 0, 0, 1, {}, {}, {} }); break;
        case 11: plan.layers.clear(); break;
    }
}

struct Heard
{
    std::vector<float> sound;
    bool wasTooLate = false;
};

/** What comes out up to `to` if each of the plans arrives a second before it begins to apply. */
Heard perform (const std::vector<Compiled>& plans, Frame to)
{
    engine::Engine engine;
    std::array<float, engine::quantum> left {}, right {};
    engine::Output out;
    out.master = { left.data(), right.data() };
    Heard heard;
    std::size_t next = 0;

    while (engine.position() < to)
    {
        while (next < plans.size() && (next == 0 || engine.position() >= plans[next].plan->validFrom - second)) engine.publish (plans[next++].plan);
        engine.render (out);
        heard.sound.insert (heard.sound.end(), left.begin(), left.end());
        for (engine::Event e; engine.nextEvent (e);) heard.wasTooLate |= e.kind == engine::Event::Kind::planTooLate;
    }

    return heard;
}
}

TEST_CASE ("random edits of the future are never heard before they apply", "[plan][sound][edit]")
{
    const auto shelf = crate();
    const auto sound = playing ([] (const Track& t) { return band (t.analysis->grid, 300 + 60 * (int) t.id); }, shelf, { 1, 2, 3, 4 });
    std::mt19937 random (11);
    const auto pick = [&] (int count) { return (int) (random() % (unsigned) count); };

    for (const auto* style : { "bass swap", "echo out", "loop roll", "vocal over", "brake", "drop swap", "filter fade", "stem relay" })
    {
        auto plan = busySet (shelf, style);
        std::vector<Compiled> plans { compiled (plan, shelf, sound) };

        // A chain of edits, each on top of the one before.
        for (int tries = 0; tries < 40 && plans.size() < 4; ++tries)
        {
            auto edited = plan;
            change (edited, pick);
            if (! applyStyle (edited.mixes[0], edited, shelf) || ! applyStyle (edited.mixes[1], edited, shelf)) continue;

            auto options = sound;
            options.current = plans.back().plan;
            options.currentTimeline = plans.back().timeline;
            options.revision = plans.size();
            options.validFrom = (plans.back().plan->validFrom + second * 3 / 2 + pick (3 * 44100)) / engine::quantum * engine::quantum;
            options.takenDecks = pick (4) == 0 ? 1u << pick (4) : 0;
            auto next = compile (edited, shelf, options);
            if (! next) continue;
            plans.push_back (*next);
            plan = edited;
        }

        REQUIRE (plans.size() == 4);
        const auto withAll = perform (plans, plans.back().plan->validFrom + second);
        CHECK (! withAll.wasTooLate);

        for (std::size_t i = 1; i < plans.size(); ++i)
        {
            const auto fence = plans[i].plan->validFrom;
            const auto without = perform ({ plans.begin(), plans.begin() + (std::ptrdiff_t) i }, fence);
            const auto [a, b] = std::mismatch (without.sound.begin(), without.sound.end(), withAll.sound.begin());
            INFO (style << ", edit " << i << ", fence " << fence << ", first difference " << a - without.sound.begin());
            CHECK (a == without.sound.end());
        }
    }
}
}
