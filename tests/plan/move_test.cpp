#include "Sounds.h"
#include "plan/Moves.h"
#include "plan/Notation.h"
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <cmath>

/** What DJs do by hand, as plans have it. */
namespace spritz::plan::test
{
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;

namespace
{
Shelf oneTrack (bool hasStems = true)       { return { { .id = 1, .bpm = 120, .hasStems = hasStems }, { .id = 2, .bpm = 123, .hasStems = hasStems } }; }

SetPlan with (std::string move, double atBar, double bars)
{
    SetPlan plan;
    Item item; item.id = 1; item.track = 1; item.outBar = 24;
    plan.items.push_back (item);
    Gesture g; g.id = 2; g.over = 1; g.atBar = atBar; g.move = std::move (move); g.bars = bars;
    plan.gestures.push_back (g);
    plan.nextId = 3;
    return plan;
}

Frame frameOf (const Compiled& c, double beat)      { return (Frame) c.plan->tempo.frameAt (beat); }
}

TEST_CASE ("moves are found by name, and by a part that only one has", "[plan][move]")
{
    for (auto& m : moves())
    {
        REQUIRE (findMove (m.name) != nullptr);
        CHECK (findMove (m.name)->name == m.name);
        CHECK (m.shortestBars <= m.usualBars);
        CHECK (m.usualBars <= m.longestBars);
        CHECK (! lanesOf (m).empty());
    }
    CHECK (findMove ("Tape-Stop") == findMove ("tape stop"));
    CHECK (findMove ("wobb") == findMove ("wobble"));
    CHECK (findMove ("build") == nullptr);
    CHECK (findMove ("") == nullptr);
}

TEST_CASE ("after a move everything is where it would have been", "[plan][move]")
{
    const auto shelf = oneTrack();
    auto plain = with ("gap", 8, 1);
    plain.gestures.clear();
    const auto before = compiled (plain, shelf);

    for (auto& m : moves())
        for (const double bars : { m.shortestBars, m.usualBars, std::min (m.longestBars, 14.0) })
        {
            const auto c = compiled (with (std::string (m.name), 8, bars), shelf);
            INFO (m.name << " for " << bars << " bars: " << all (c.notices));
            CHECK (c.notices.empty());
            CHECK (c.timeline->end == before.timeline->end);

            // Some let their effect ring for a bar longer.
            const double end = (8 + bars) * 4;
            for (const double beat : { 4.0, 31.9, end + 0.1, end + 1.3, end + 4.1 })
            {
                REQUIRE (beatOn (c, 0, shelf, beat));
                CHECK (*beatOn (c, 0, shelf, beat) == Approx (*beatOn (before, 0, shelf, beat)).margin (0.002));
            }
            for (const auto& lane : lanesOf (m))
            {
                if (! findParam (lane)) continue;
                INFO (lane);
                CHECK (valueOn (c, 0, lane, frameOf (c, end + 4.1)) == Approx (valueOn (before, 0, lane, frameOf (before, end + 4.1))).margin (0.001));
                if (lane.find ('.') == std::string::npos || lane.starts_with ("roll")) CHECK (valueOn (c, 0, lane, frameOf (c, end + 0.2)) == Approx (valueOn (before, 0, lane, frameOf (before, end + 0.2))).margin (0.001));
            }
        }
}

TEST_CASE ("no move clicks", "[plan][move][sound]")
{
    // On a lasting note there is nothing for a step to hide behind.
    for (const bool hasStems : { false, true })
        for (const auto& m : moves())
        {
            if (m.needsStems && ! hasStems) continue;
            const auto shelf = oneTrack (hasStems);
            const double bars = std::min (m.usualBars, 2.0);
            const auto c = compiled (with (std::string (m.name), 4, bars), shelf, playing ([&] (const Track&) { return note (hasStems ? numStems : 1); }, shelf, { 1 }));
            const auto from = frameOf (c, 15), to = frameOf (c, (4 + bars) * 4 + 6);
            const auto sound = rendered (c, from, to);
            const auto& x = sound.decks[0][0];

            float sharpest = 0, loudest = 0;
            std::size_t where = 0;
            for (std::size_t i = 2; i < x.size(); ++i)
            {
                loudest = std::max (loudest, std::abs (x[i]));
                if (const float bend = std::abs (x[i] - 2 * x[i - 1] + x[i - 2]); bend > sharpest) { sharpest = bend; where = i; }
            }
            INFO (m.name << ", stems " << hasStems << ", beat " << c.plan->tempo.beatAt ((double) where + (double) sound.from) - 16 << " of the move, loudest " << loudest);
            CHECK (loudest < 0.75);
            if (m.name != "noise build") CHECK (sharpest < 0.02);
        }
}

TEST_CASE ("every move can be heard", "[plan][move][sound]")
{
    const auto shelf = oneTrack();
    const auto sounds = playing ([] (const Track& t) { return band (t.analysis->grid, notePeriod); }, shelf, { 1 });
    const auto play = [&] (const SetPlan& plan) { const auto c = compiled (plan, shelf, sounds); return rendered (c, frameOf (c, 15), frameOf (c, 24)).decks[0][0]; };
    auto none = with ("gap", 4, 1);
    none.gestures.clear();
    const auto plain = play (none);

    for (auto& m : moves())
    {
        // Every beat of this band is like the others, so another order of them is the same. See below.
        if (m.name == "chop") continue;
        const auto x = play (with (std::string (m.name), 4, std::max (1.0, m.shortestBars)));
        REQUIRE (x.size() == plain.size());
        double apart = 0, all = 0;
        for (std::size_t i = 0; i < x.size(); ++i) { apart += std::pow (x[i] - plain[i], 2); all += std::pow (plain[i], 2); }
        INFO (m.name);
        CHECK (apart > 0.005 * all);
    }
}

TEST_CASE ("a frozen echo lasts until the track is back", "[plan][move][sound]")
{
    const auto shelf = oneTrack (false);
    for (const double bars : { 1.0, 2.0, findMove ("echo freeze")->longestBars })
    {
        const auto c = compiled (with ("echo freeze", 8, bars), shelf, playing ([] (const Track& t) { return band (t.analysis->grid, notePeriod); }, shelf, { 1 }));
        const double end = (8 + bars) * 4;
        const auto from = frameOf (c, 30);
        const auto sound = rendered (c, from, frameOf (c, end));       // in one go, as the echo comes from the beginning
        const auto level = [&] (double beat)
        {
            const auto first = (std::size_t) (frameOf (c, beat) - from), last = (std::size_t) (frameOf (c, beat + 0.9) - from);
            double sum = 0;
            for (auto i = first; i < last; ++i) sum += std::pow (sound.decks[0][0][i], 2);
            return 10 * std::log10 (sum / (double) (last - first) + 1.0e-12);
        };
        const double before = level (30), last = level (end - 1);
        INFO (bars << " bars, " << before << " dB before and " << last << " dB at the end");
        CHECK (last > before - 22);
        CHECK (last < before);
    }
}

TEST_CASE ("chopped beats sound on the beat", "[plan][move][sound]")
{
    const auto shelf = oneTrack (false);
    for (const auto* move : { "chop", "stutter", "bass out", "tone play" })
    {
        const auto c = compiled (with (move, 8, 2), shelf, playing ([] (const Track& t) { return clicks (t.analysis->grid); }, shelf, { 1 }));
        const auto sound = rendered (c, 0, frameOf (c, 48));
        for (double beat = 28; beat < 47; ++beat)
        {
            const auto expected = frameOf (c, beat);
            const double there = clickNear (sound.decks[0][0], expected);
            INFO (move << ", beat " << beat);
            CHECK (std::abs (there - (double) expected) < 200);
        }
    }
}

TEST_CASE ("a chop plays the beats of a bar in another order", "[plan][move]")
{
    const auto shelf = oneTrack();
    const auto c = compiled (with ("chop", 8, 2), shelf);
    for (const auto& [beat, from] : { std::pair (32.2, 32.2), std::pair (33.2, 32.2), std::pair (34.2, 34.2), std::pair (35.2, 33.2), std::pair (37.2, 34.2), std::pair (40.2, 40.2) })
        CHECK (*beatOn (c, 0, shelf, beat) == Approx (from).margin (0.01));
}

TEST_CASE ("a shift plays another place, and time goes on underneath", "[plan][move]")
{
    const auto shelf = oneTrack();
    auto plan = with ("gap", 8, 1);
    plan.gestures.clear();
    const auto lane = parseLane ("shift", "0 9:-4 10:8 11:0");
    REQUIRE (lane);
    plan.items[0].lanes.push_back (*lane);
    const auto c = compiled (plan, shelf);
    CHECK (*beatOn (c, 0, shelf, 31.5) == Approx (31.5).margin (0.01));
    CHECK (*beatOn (c, 0, shelf, 33) == Approx (29).margin (0.01));
    CHECK (*beatOn (c, 0, shelf, 37) == Approx (45).margin (0.01));
    CHECK (*beatOn (c, 0, shelf, 41) == Approx (41).margin (0.01));
    CHECK_FALSE (parseLane ("shift", "0 9-10:-4"));

    // There is nothing before the track, so it stays where it is.
    plan.items[0].lanes[0].curve = { -8, { { 1, 1, 0, Curve::Shape::jump } } };
    CHECK (beatOn (compiled (plan, shelf), 0, shelf, 2).has_value());
}

TEST_CASE ("a move leaves what lanes do around it", "[plan][move]")
{
    std::vector<Lane> lanes { *parseLane ("low", "0 1-17:-12 17:0") };
    Gesture g; g.move = "bass out"; g.bars = 4;
    writeMove (lanes, g, 4, [] (auto) { return 0.0f; });
    REQUIRE (lanes.size() == 1);
    const auto old = parseLane ("low", "0 1-17:-12 17:0")->curve;
    const auto unit = findLaneInfo ("low")->unit;
    const auto& now = lanes[0].curve;
    for (const double bar : { 0.0, 2.0, 3.9, 8.5, 12.0, 15.9, 20.0 }) CHECK (now.valueAt (bar, unit) == Approx (old.valueAt (bar, unit)).margin (0.02));
    for (const double bar : { 4.0, 6.0, 7.9 }) CHECK (now.valueAt (bar, unit) == 0);
    for (std::size_t i = 1; i < now.steps.size(); ++i) CHECK (now.steps[i].startBar >= now.steps[i - 1].endBar - 1.0e-9);
}

TEST_CASE ("in a mix a move goes into the mix, and is cut off at its ends", "[plan][move]")
{
    const auto shelf = oneTrack();
    auto plan = pairOf ("bass swap", 40, 16, 8, shelf);
    const auto add = [&] (int over, double bar, std::string move, double bars) { Gesture g; g.id = plan.nextId++; g.over = over; g.atBar = bar; g.move = std::move (move); g.bars = bars; plan.gestures.push_back (g); };
    const int first = plan.items[0].id, second = plan.items[1].id;
    add (first, 36, "filter build", 8);
    add (first, 44, "echo throw", 1);
    add (second, 2, "gap", 0.25);
    add (first, 70, "gap", 0.25);
    std::vector<std::string> notices;
    const auto made = performMoves (plan, shelf, notices);

    const auto has = [] (const std::vector<Lane>& lanes, std::string_view name) { return std::any_of (lanes.begin(), lanes.end(), [&] (auto& l) { return printedLaneName (l.param) == name; }); };
    CHECK (has (made.items[0].lanes, "highpass"));
    CHECK (has (made.mixes[0].outLanes, "echo"));
    CHECK (has (made.mixes[0].inLanes, "vol"));
    CHECK_THAT (all (notices), ContainsSubstring ("cut off after 4 bars"));
    CHECK_THAT (all (notices), ContainsSubstring ("isn't heard"));
    CHECK (barsUntilMixDecides (plan, plan.gestures[0]) == Approx (4));
    CHECK_FALSE (barsUntilMixDecides (plan, plan.gestures[1]));
    CHECK (compiled (plan, shelf).timeline->end == compiled ([&] { auto p = plan; p.gestures.clear(); return p; }(), shelf).timeline->end);
}

TEST_CASE ("what needs stems says so without them", "[plan][move]")
{
    const auto shelf = oneTrack (false);
    CHECK_THAT (all (compiled (with ("voice alone", 8, 4), shelf).notices), ContainsSubstring ("needs the stems"));
}
}
