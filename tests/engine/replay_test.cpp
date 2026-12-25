#include "ClickDetector.h"
#include "RandomPlan.h"
#include "engine/Renderer.h"
#include "engine/mixer/Mixer.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

/** The same music, made in different ways, has to be the same to the last bit: that is what lets an agent
    judge a mix before anybody hears it. */
using namespace spritz;
using namespace spritz::engine;
using namespace spritz::engine::test;

namespace
{
std::size_t firstDifference (const std::vector<float>& a, const std::vector<float>& b)
{
    const auto n = std::min (a.size(), b.size());
    return (std::size_t) (std::mismatch (a.begin(), a.begin() + (std::ptrdiff_t) n, b.begin()).first - a.begin());
}

std::shared_ptr<CompiledPlan> revised (const CompiledPlan& plan, std::uint64_t revision, Frame validFrom)
{
    auto next = std::make_shared<CompiledPlan> (plan);
    next->revision = revision;
    next->validFrom = validFrom;
    return next;
}

bool isFinite (const std::vector<float>& x)
{
    return std::all_of (x.begin(), x.end(), [] (float v) { return std::isfinite (v) && std::abs (v) <= 1; });
}
}

TEST_CASE ("What hands did to a plan can be rendered again, bit for bit", "[engine][replay]")
{
    for (std::uint32_t seed = 1; seed <= 3; ++seed)
    {
        CAPTURE (seed);
        Dice dice (seed);
        const auto plan = RandomPlan { .decks = 3, .beats = 48 }.make (seed);
        Device live;
        live.engine.publish (plan);

        std::vector<Command> sent;
        RenderRequest again { .plan = plan, .preRollSeconds = -1 };

        while (live.engine.position() < 12 * 44100)
        {
            live.run (1 + dice.below (120));
            const Command c { randomTouch (dice, 3), asSoonAsPossible, (std::uint32_t) sent.size() };
            sent.push_back (c);
            REQUIRE (live.engine.send (c));
        }
        live.run (10);

        // Like a journal: what was applied, and when.
        for (const auto& e : live.takeEvents())
        {
            if (e.kind != Event::Kind::commandApplied) continue;
            auto c = sent[e.a];
            c.at = e.at;
            again.commands.push_back (c);
        }
        REQUIRE (again.commands.size() == sent.size());

        const auto latency = (std::size_t) Mixer (Config {}).latency();
        again.to = (Frame) (live.heard.size() - latency);
        const auto rendered = render (again);
        live.heard.erase (live.heard.begin(), live.heard.begin() + (std::ptrdiff_t) latency);
        CHECK (firstDifference (live.heard, rendered.master[0]) == live.heard.size());
        CHECK (isFinite (live.heard));
    }
}

TEST_CASE ("Plans that only change the future leave everything before it alone", "[engine][replay]")
{
    for (std::uint32_t seed = 11; seed <= 14; ++seed)
    {
        CAPTURE (seed);
        Dice dice (seed);
        const auto plan = RandomPlan { .decks = 3, .beats = 48 }.make (seed);
        const Frame end = 10 * 44100 / 64 * 64;

        Device untouched, busy;
        untouched.engine.publish (plan);
        busy.engine.publish (plan);
        untouched.runTo (end);

        // Every now and then a plan that is the same, and at last one in which everything is different.
        std::uint64_t revision = 1;
        const Frame turn = end - 64 * 1500;
        while (busy.engine.position() + busy.engine.guard() + 64 * 80 < turn)
        {
            busy.engine.publish (revised (*plan, ++revision, busy.engine.position() + busy.engine.guard()));
            busy.run (1 + dice.below (80));
        }

        auto last = revised (*plan, ++revision, turn);
        for (std::size_t d = 0; d < 3; ++d)
        {
            auto& segments = last->decks[d];
            // One that fades in across the turn is already heard.
            std::erase_if (segments, [&] (const Segment& s) { return s.start - (Frame) s.fadeIn >= turn; });
            for (auto& s : segments)
                if (s.start < turn) s.end = std::min (s.end, turn + (Frame) s.fadeOut);
        }
        for (auto& lane : last->lanes)
        {
            if (lane.points.back().at >= turn) continue;
            lane.points.back().curve = LanePoint::Curve::hold;
            lane.points.push_back ({ turn, infoFor (lane.id).defaultValue, LanePoint::Curve::hold });
        }

        busy.engine.publish (last);
        busy.runTo (end);

        const auto same = firstDifference (untouched.heard, busy.heard);
        CHECK (same >= (std::size_t) turn);
        CHECK (same < (std::size_t) end);
        CHECK (busy.engine.snapshot().planRevision == revision);
        CHECK (isFinite (busy.heard));

        int refused = 0;
        for (const auto& e : busy.takeEvents()) refused += e.kind == Event::Kind::planTooLate ? 1 : 0;
        CHECK (refused == 0);
    }
}

TEST_CASE ("A part of a random plan is the same as the whole of it there", "[engine][replay]")
{
    for (std::uint32_t seed = 21; seed <= 23; ++seed)
    {
        CAPTURE (seed);
        RenderRequest request { .plan = RandomPlan { .decks = 4, .beats = 40 }.make (seed), .to = 16 * 44100, .preRollSeconds = -1 };
        const auto whole = render (request);
        REQUIRE (levelOf (whole.master[0], 0, whole.master[0].size()) > -50);

        request.from = 9 * 44100 + 17;
        request.to = 12 * 44100 + 5;
        const auto part = render (request);
        CHECK (std::equal (part.master[1].begin(), part.master[1].end(), whole.master[1].begin() + (std::ptrdiff_t) request.from));
    }
}

TEST_CASE ("A short run-up is enough to judge a part of a plan", "[engine][replay]")
{
    // Without a stretcher, whose phases go back to where it began, next to nothing should be left of the difference.
    for (std::uint32_t seed = 31; seed <= 32; ++seed)
    {
        CAPTURE (seed);
        RenderRequest request { .plan = RandomPlan { .decks = 3, .beats = 60, .effects = 0, .withStretch = false }.make (seed), .to = 20 * 44100, .preRollSeconds = -1 };
        const auto whole = render (request);
        request.from = 15 * 44100;
        request.preRollSeconds = 8;
        const auto part = render (request);

        std::vector<float> difference (part.master[0].size());
        for (std::size_t i = 0; i < difference.size(); ++i) difference[i] = part.master[0][i] - whole.master[0][i + (std::size_t) request.from];
        CHECK (levelOf (difference, 0, difference.size()) < levelOf (part.master[0], 0, difference.size()) - 70);
    }

    // With one, what counts is how loud each moment is.
    RenderRequest request { .plan = RandomPlan { .decks = 2, .beats = 60, .effects = 0 }.make (35), .to = 20 * 44100, .preRollSeconds = -1 };
    const auto whole = render (request);
    request.from = 14 * 44100;
    request.preRollSeconds = 8;
    const auto part = render (request);
    for (std::size_t i = 0; i + 22050 < part.master[0].size(); i += 22050)
    {
        const auto at = i + (std::size_t) request.from;
        CHECK (std::abs (levelOf (part.master[0], i, i + 22050) - levelOf (whole.master[0], at, at + 22050)) < 1.0);
    }
}
