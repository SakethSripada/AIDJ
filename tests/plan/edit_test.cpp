#include "Invented.h"
#include "plan/Notation.h"
#include "plan/compile/Splice.h"
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <random>

/** What happens to music that is playing while the plan changes. */
namespace spritz::plan::test
{
using Catch::Approx;

namespace
{
Shelf fourTracks()
{
    return { { .id = 1, .bpm = 124, .loudness = -9 }, { .id = 2, .bpm = 126 }, { .id = 3, .bpm = 122, .hasStems = false, .loudness = -11 },
             { .id = 4, .bpm = 131, .key = "F#m", .vocals = { { 0, 200 } } } };
}

SetPlan longSet (const Shelf& shelf)
{
    SetPlan plan;
    const char* names[] = { "bass swap", "echo out", "drum bridge", "loop out", "filter fade" };

    for (int i = 0; i < 6; ++i)
    {
        Item item; item.id = i + 1; item.track = i % 4 + 1;
        plan.items.push_back (item);
        if (i == 0) continue;

        const auto* style = findStyle (names[i - 1]);
        Mix mix; mix.id = 10 + i; mix.from = i; mix.to = i + 1; mix.atBar = 80; mix.style = style->name;
        mix.bars = style->usualBars; mix.switchBar = mix.bars * style->switchAt;
        plan.mixes.push_back (mix);
        REQUIRE (applyStyle (plan.mixes.back(), plan, shelf));
    }

    plan.nextId = 20;
    return plan;
}

/** Everything that can be heard before a frame is the same in both. */
void checkSamePast (const Compiled& before, const Compiled& after, Frame fence)
{
    std::mt19937 random (3);

    for (int i = 0; i < 400; ++i)
    {
        const Frame frame = i < 20 ? fence - 1 - i * 37 : (Frame) (random() % (unsigned long) std::max<Frame> (1, fence));
        if (frame < 0) continue;
        REQUIRE (after.plan->tempo.beatAt ((double) frame) == Approx (before.plan->tempo.beatAt ((double) frame)).margin (1.0e-7));

        for (std::size_t deck = 0; deck < before.plan->decks.size(); ++deck)
        {
            const auto at = [&] (const Compiled& c) -> std::pair<const engine::Segment*, double>
            {
                for (const auto& s : c.plan->decks[deck])
                    if (frame >= s.start && frame < s.end) return { &s, sourceFrameAt (s, c.plan->tempo, (double) frame) };
                return { nullptr, 0 };
            };

            const auto [a, positionA] = at (before);
            const auto [b, positionB] = at (after);
            INFO ("deck " << deck << ", frame " << frame << " of " << fence);
            REQUIRE ((a == nullptr) == (b == nullptr));
            if (a == nullptr) continue;
            REQUIRE (a->id == b->id);
            REQUIRE (positionA == Approx (positionB).margin (0.05));
        }

        for (const auto& lane : before.plan->lanes)
        {
            const auto same = std::find_if (after.plan->lanes.begin(), after.plan->lanes.end(), [&] (auto& l) { return l.id == lane.id; });
            REQUIRE (same != after.plan->lanes.end());
            INFO ("deck " << (int) lane.id.scope << " " << printedName (lane.id) << ", frame " << frame << " of " << fence);
            REQUIRE (laneValueAt (same->points, frame) == Approx (laneValueAt (lane.points, frame)).margin (0.003).epsilon (0.003));
        }
    }
}

/** What the engine relies on. */
void checkSound (const Compiled& c)
{
    for (const auto& deck : c.plan->decks)
        for (std::size_t i = 0; i < deck.size(); ++i)
        {
            const auto& s = deck[i];
            REQUIRE (s.end > s.start);
            if (i > 0) REQUIRE (s.start >= deck[i - 1].end);
            REQUIRE (s.anchors.size() >= 2);
            for (std::size_t k = 1; k < s.anchors.size(); ++k) REQUIRE (s.anchors[k].setBeat > s.anchors[k - 1].setBeat);
            for (std::size_t k = 1; k < s.tape.size(); ++k) REQUIRE (s.tape[k].tapeStart == Approx (s.tape[k - 1].tapeEnd()).epsilon (1.0e-12));
        }

    for (const auto& lane : c.plan->lanes)
    {
        REQUIRE (! lane.points.empty());
        for (std::size_t i = 1; i < lane.points.size(); ++i) REQUIRE (lane.points[i].at >= lane.points[i - 1].at);
        for (const auto& p : lane.points) REQUIRE (std::isfinite (p.value));
    }
}
}

TEST_CASE ("compiling the same plan again changes nothing", "[plan][edit]")
{
    const auto shelf = fourTracks();
    const auto plan = longSet (shelf);
    const auto first = compiled (plan, shelf);
    checkSound (first);

    for (const double beat : { 10.0, 330.0, 345.0, 700.0, 1300.0 })
    {
        const auto again = compiled (plan, shelf, editedAt (first, (Frame) first.plan->tempo.frameAt (beat)));
        INFO ("beat " << beat);
        checkSamePast (first, again, first.timeline->end);
        CHECK (std::equal (again.plan->tempo.points().begin(), again.plan->tempo.points().end(), first.plan->tempo.points().begin(), first.plan->tempo.points().end()));
        CHECK (again.notices.size() <= first.notices.size());
    }
}

TEST_CASE ("what plays keeps its place when something before the next mix changes", "[plan][edit]")
{
    const auto shelf = fourTracks();
    auto plan = longSet (shelf);
    const auto first = compiled (plan, shelf);
    const Frame fence = first.timeline->mixes[0].switchFrame / 64 * 64;

    // In the middle of the first mix a track is put between, and the end of the mix is moved.
    Item item; item.id = 30; item.track = 4;
    plan.items.insert (plan.items.begin() + 2, item);
    auto& old = *plan.mix (12);
    old.from = 30;
    Mix mix; mix.id = 31; mix.from = 2; mix.to = 30; mix.atBar = 48; mix.bars = 8; mix.switchBar = 4; mix.style = "short blend";
    REQUIRE (applyStyle (mix, plan, shelf));
    plan.mixes.push_back (mix);
    plan.mix (11)->bars = 24;
    REQUIRE (applyStyle (*plan.mix (11), plan, shelf));

    const auto second = compiled (plan, shelf, editedAt (first, fence));
    checkSamePast (first, second, fence);
    checkSound (second);

    CHECK (second.timeline->find (1)->deck == first.timeline->find (1)->deck);
    CHECK (second.timeline->find (2)->startBeat == first.timeline->find (2)->startBeat);
    CHECK (second.plan->decks[1].front().id == first.plan->decks[1].front().id);
    CHECK (second.timeline->mixes[0].endBeat == Approx (first.timeline->mixes[0].endBeat + 32));
    CHECK (second.timeline->find (30)->deck == 0);
    CHECK (all (second.notices).find ("jumps") == std::string::npos);
}

TEST_CASE ("a mix that should have begun already comes in where it would be", "[plan][edit]")
{
    const Shelf shelf { { .id = 1 }, { .id = 2 } };
    auto plan = pairOf ("bass swap", 96, 16, 8, shelf);
    const auto first = compiled (plan, shelf);

    plan.mixes[0].atBar = 62;
    const auto second = compiled (plan, shelf, editedAt (first, (Frame) first.plan->tempo.frameAt (64 * 4)));
    const auto& s = second.plan->decks[1].at (0);
    CHECK (s.start == second.plan->validFrom);
    CHECK (beatOn (second, 1, shelf, 65 * 4).value() == Approx (12));
    CHECK (all (second.notices).find ("x3 begins 8 beats before what can still be changed") != std::string::npos);
    checkSamePast (first, second, second.plan->validFrom);

    // And it goes on like that when something else is edited later.
    const auto third = compiled (plan, shelf, editedAt (second, (Frame) first.plan->tempo.frameAt (66 * 4)));
    checkSamePast (second, third, second.timeline->end);
}

TEST_CASE ("a change to what is playing takes effect at the fence only", "[plan][edit]")
{
    const Shelf shelf { { .id = 1 }, { .id = 2 } };
    auto plan = pairOf ("bass swap", 96, 16, 8, shelf);
    const auto first = compiled (plan, shelf);
    const Frame fence = (Frame) first.plan->tempo.frameAt (40 * 4) / 64 * 64;

    // Entered 8 bars later than it was: that can't have happened any more.
    plan.items[0].inBar = 8;
    const auto second = compiled (plan, shelf, editedAt (first, fence));
    checkSamePast (first, second, fence);
    const auto& deck = second.plan->decks[0];
    REQUIRE (deck.size() == 2);
    CHECK (deck[0].end == fence);
    CHECK (deck[1].start == fence);
    CHECK (deck[1].id != deck[0].id);
    CHECK (all (second.notices).find ("jumps") != std::string::npos);
}

TEST_CASE ("lanes and tempo change at the fence without a step in the past", "[plan][edit]")
{
    const auto shelf = fourTracks();
    auto plan = longSet (shelf);
    const auto first = compiled (plan, shelf);
    const Frame fence = first.timeline->mixes[0].switchFrame / 64 * 64;
    const double fenceBeat = first.plan->tempo.beatAt ((double) fence);

    plan.mixes[0].tempo = Curve { 124, { { 0, 16, 124, Curve::Shape::glide } } };
    plan.mixes[0].inLanes.push_back (*parseLane ("echo", "50%"));
    const auto second = compiled (plan, shelf, editedAt (first, fence));
    checkSamePast (first, second, fence);
    checkSound (second);
    CHECK (valueOn (second, 1, "echo", fence - 1) == 0);
    CHECK (valueOn (second, 1, "echo", fence) == 0.5);

    const auto bpm = [&] (double beat) { return second.plan->tempo.bpmAt (second.plan->tempo.frameAt (beat)); };
    CHECK (bpm (fenceBeat) == Approx (125).margin (0.05));
    CHECK (bpm (fenceBeat + 1) == Approx (125).margin (0.1));
    CHECK (bpm (fenceBeat + 60) == Approx (124).margin (0.01));
}

TEST_CASE ("a new way to a jump of the tempo stops short of it", "[plan][edit]")
{
    const Shelf shelf { { .id = 1, .bpm = 100 }, { .id = 2, .bpm = 128 } };
    auto plan = pairOf ("echo out", 64, 4, 2, shelf);
    const auto first = compiled (plan, shelf);
    const double jump = first.timeline->mixes[0].switchBeat;

    plan.startBpm = 102;
    const auto second = compiled (plan, shelf, editedAt (first, (Frame) first.plan->tempo.frameAt (jump - 24)));
    checkSamePast (first, second, second.plan->validFrom);
    const auto bpm = [&] (double beat) { return second.plan->tempo.bpmAt (second.plan->tempo.frameAt (beat)); };
    CHECK (bpm (jump - 0.01) == Approx (102).margin (0.01));
    CHECK (bpm (jump + 0.01) == Approx (128));
}

TEST_CASE ("items of the past can be taken off the plan", "[plan][edit]")
{
    const auto shelf = fourTracks();
    auto plan = longSet (shelf);
    const auto first = compiled (plan, shelf);
    const double beat = first.timeline->find (3)->startBeat + 100;
    const Frame fence = (Frame) first.plan->tempo.frameAt (beat);

    plan.items.erase (plan.items.begin(), plan.items.begin() + 2);
    std::erase_if (plan.mixes, [] (auto& m) { return m.from <= 2; });
    const auto second = compiled (plan, shelf, editedAt (first, fence));
    checkSamePast (first, second, second.plan->validFrom);
    CHECK (second.timeline->find (3)->startBeat == first.timeline->find (3)->startBeat);
    CHECK (second.timeline->find (6)->startBeat == Approx (first.timeline->find (6)->startBeat));
}

TEST_CASE ("a voice that is taken away doesn't leave as a whole track", "[plan][edit]")
{
    const Shelf shelf { { .id = 1 }, { .id = 2 }, { .id = 3 } };
    auto plan = pairOf ("bass swap", 96, 16, 8, shelf);
    plan.layers = { Layer { 7, 1, 40, 3, 32, 16, maskOf (Stem::vocals), {}, 2, 0, 1, {}, {}, {} } };
    const auto first = compiled (plan, shelf);
    const int deck = first.timeline->find (7)->deck;

    // Another one comes later on the same deck, whole.
    plan.layers = { Layer { 8, 1, 64, 2, 32, 16, allStems, {}, 0, 0, 1, {}, {}, {} } };
    const auto second = compiled (plan, shelf, editedAt (first, (Frame) first.plan->tempo.frameAt (45 * 4)));
    const Frame fence = second.plan->validFrom, next = second.timeline->find (8)->start;
    REQUIRE (second.timeline->find (8)->deck == deck);
    REQUIRE (second.plan->decks[(std::size_t) deck].front().end == fence);

    // The engine fades it out from the fence on, and until then it is still a voice.
    CHECK (valueOn (second, deck, "drums", fence + 4410) == 0);
    CHECK (valueOn (second, deck, "vocals", fence + 4410) == 1);
    CHECK (valueOn (second, deck, "key", fence + 4410) == 2);
    CHECK (valueOn (second, deck, "drums", next - 1000) == 1);
    CHECK (valueOn (second, deck, "key", next - 1000) == 0);

    plan.layers.clear();
    const auto third = compiled (plan, shelf, editedAt (first, fence));
    CHECK (valueOn (third, deck, "drums", fence + 44100 * 20) == 0);
}

TEST_CASE ("random edits never touch what has been heard", "[plan][edit]")
{
    const auto shelf = fourTracks();
    std::mt19937 random (5);
    const auto pick = [&] (int count) { return (int) (random() % (unsigned) count); };

    for (int round = 0; round < 12; ++round)
    {
        auto plan = longSet (shelf);
        auto playing = compiled (plan, shelf);
        Frame fence = 0;
        int accepted = 0;

        for (int step = 0; step < 25; ++step)
        {
            fence = std::min (playing.timeline->end - 44100, fence + 44100 * (2 + pick (60)));
            auto edited = plan;
            auto& mix = edited.mixes[(std::size_t) pick ((int) edited.mixes.size())];
            auto& item = edited.items[(std::size_t) pick ((int) edited.items.size())];

            switch (pick (9))
            {
                case 0: mix.atBar += pick (17) - 8; break;
                case 1: mix.bars = std::max (1, pick (33)); mix.switchBar = mix.bars / 2; break;
                case 2: mix.style = styles()[(std::size_t) pick ((int) styles().size())].name; break;
                case 3: item.loops.push_back ({ (double) pick (96), 1.0 + pick (8), 1 + pick (4) }); break;
                case 4: item.skips.push_back ({ (double) pick (64), (double) pick (64) }); break;
                case 5: item.gainDb = (float) pick (6) - 3; break;
                case 6: item.track = 1 + pick (4); break;
                case 7: mix.outLanes.push_back (*parseLane ("low", "0 3-9:-12~s 12:off")); break;
                case 8: edited.layers.push_back (Layer { edited.nextId++, item.id, (double) pick (90), 1 + pick (4), 32, 16, maskOf (Stem::vocals), {}, 0, 0, 1, {}, {}, {} }); break;
            }

            if (! applyStyle (mix, edited, shelf)) continue;
            auto options = editedAt (playing, fence);
            options.takenDecks = pick (4) == 0 ? 1u << pick (4) : 0;
            auto next = compile (edited, shelf, options);
            if (! next) { REQUIRE (! next.error().message.empty()); continue; }

            INFO ("round " << round << ", step " << step);
            checkSound (*next);
            checkSamePast (playing, *next, options.validFrom);
            playing = *next;
            plan = edited;
            ++accepted;
        }

        CHECK (accepted > 5);
    }
}
}
