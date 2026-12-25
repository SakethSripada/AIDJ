#include "Invented.h"
#include "plan/Notation.h"
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

namespace spritz::plan::test
{
using Catch::Approx;

namespace
{
bool mentions (const std::string& text, std::string_view part)      { return text.find (part) != std::string::npos; }

std::string problem (const SetPlan& plan, const TrackSource& shelf, const CompileOptions& options = withSound())
{
    const auto result = compile (plan, shelf, options);
    REQUIRE (! result);
    return result.error().message;
}

Lane lane (std::string_view name, std::string_view text)
{
    const auto l = parseLane (name, text);
    REQUIRE (l);
    return *l;
}

SetPlan alone (double inBar = 0, double outBar = 0)
{
    SetPlan plan;
    Item item;
    item.id = 1; item.track = 1; item.inBar = inBar; item.outBar = outBar;
    plan.items = { item };
    plan.nextId = 2;
    return plan;
}
}

TEST_CASE ("two tracks run beat on beat through their mix", "[plan][compile]")
{
    // Grids that start at odd places, and tempos 2.5 % apart.
    const Shelf shelf { { .id = 1, .bpm = 120, .firstDownbeat = 0.3127 }, { .id = 2, .bpm = 123, .firstDownbeat = 1.041 } };
    const auto c = compiled (pairOf ("bass swap", 96, 16, 8, shelf, 16), shelf);
    const auto& mix = c.timeline->mixes.at (0);
    CHECK (mix.startBeat == Approx (96 * 4));
    CHECK (mix.switchBeat == Approx (104 * 4));
    CHECK (mix.endBeat == Approx (112 * 4));

    double worst = 0;
    for (double beat = mix.startBeat + 0.01; beat < mix.endBeat; beat += 0.37)
    {
        worst = std::max (worst, std::abs (beatOn (c, 0, shelf, beat).value() - beat));
        worst = std::max (worst, std::abs (beatOn (c, 1, shelf, beat).value() - (beat - 80 * 4)));
    }

    // Beats, so this is a hundredth of a frame.
    CHECK (worst < 1.0e-6);
    CHECK (! beatOn (c, 0, shelf, mix.endBeat + 0.1));
    CHECK (c.timeline->find (2)->trackBeatAt (mix.switchBeat) == Approx (24 * 4));
    CHECK (mix.switchFrame == std::llround (c.plan->tempo.frameAt (416)));
}

TEST_CASE ("a track played by a drummer follows its grid", "[plan][compile]")
{
    Shelf shelf { { .id = 1 }, { .id = 2 } };
    auto wobbly = *shelf.find (1);
    auto analysis = *wobbly.analysis;
    std::vector<BeatGrid::Anchor> anchors;
    double seconds = 0.4;
    for (int bar = 0; bar <= 128; bar += 4) { anchors.push_back ({ bar * 4.0, seconds }); seconds += 8.0 + 0.08 * std::sin (bar); }
    analysis.grid = BeatGrid::fromAnchors (anchors);
    wobbly.analysis = std::make_shared<const TrackAnalysis> (analysis);

    struct One : TrackSource
    {
        TrackRef track;
        TrackRef find (TrackId) const override { return track; }
    } source;
    source.track = std::make_shared<const Track> (wobbly);

    const auto c = compiled (alone(), source);
    for (double beat = 0; beat < 500; beat += 3.3) CHECK (beatOn (c, 0, source, beat).value() == Approx (beat).margin (1.0e-6));
}

TEST_CASE ("loops and skips move what comes later and stay on the beat", "[plan][compile]")
{
    const Shelf shelf { { .id = 1 }, { .id = 2 } };
    auto plan = pairOf ("bass swap", 96, 16, 8, shelf);
    plan.items[0].loops = { { 32, 4, 3 } };
    plan.items[0].skips = { { 64, 80 } };
    const auto c = compiled (plan, shelf);

    // 8 bars more from the loop, 16 less from the skip.
    CHECK (c.timeline->mixes[0].startBeat == Approx (88 * 4));
    for (const auto& [set, track] : std::initializer_list<std::pair<double, double>> { { 31, 31 }, { 35, 35 }, { 36, 32 }, { 43.5, 35.5 }, { 44, 36 }, { 71, 63 }, { 72, 80 }, { 87, 95 } })
    {
        INFO ("bar " << set);
        CHECK (beatOn (c, 0, shelf, set * 4 + 0.01).value() == Approx (track * 4 + 0.01).margin (1.0e-6));
        CHECK (c.timeline->find (1)->trackBeatAt (set * 4 + 0.01) == Approx (track * 4 + 0.01));
    }

    // One span repeats, instead of one for each round, and there are no gaps on the tape.
    const auto& tape = c.plan->decks[0].at (0).tape;
    CHECK (std::count_if (tape.begin(), tape.end(), [] (auto& s) { return s.repeats == 3; }) == 1);
    for (std::size_t i = 1; i < tape.size(); ++i) CHECK (tape[i].tapeStart == Approx (tape[i - 1].tapeEnd()).epsilon (1.0e-12));
}

TEST_CASE ("half and double time count beats differently", "[plan][compile]")
{
    const Shelf shelf { { .id = 1, .bpm = 140 }, { .id = 2, .bpm = 70 } };
    auto plan = pairOf ("bass swap", 96, 16, 8, shelf);
    plan.items[1].tempoRatio = 2;
    const auto c = compiled (plan, shelf);
    CHECK (c.plan->tempo.points().size() == 1);
    CHECK (beatOn (c, 1, shelf, 97 * 4).value() == Approx (2));
    CHECK (! mentions (all (c.notices), "faster"));

    plan.items[1].tempoRatio = 1;
    const auto notices = all (compiled (plan, shelf).notices);
    INFO (notices);
    CHECK (mentions (notices, "at tempo ratio 2"));
}

TEST_CASE ("a loop lane halves a bar and lets the track go on after it", "[plan][compile]")
{
    const Shelf shelf { { .id = 1 }, { .id = 2 } };
    auto plan = pairOf ("", 64, 8, 4, shelf);
    plan.mixes[0].inLanes = { lane ("loop", "4 3:2 4:off") };
    const auto c = compiled (plan, shelf);
    const double start = 64 * 4;

    for (const auto& [set, track] : std::initializer_list<std::pair<double, double>> { { 3, 3 }, { 5, 1 }, { 8.5, 0.5 }, { 10.5, 0.5 }, { 12, 2 }, { 20, 10 } })
    {
        INFO ("beat " << set);
        CHECK (beatOn (c, 1, shelf, start + set).value() == Approx (track).margin (1.0e-6));
    }

    plan.items[1].lanes = { lane ("loop", "off 5:4") };
    CHECK (mentions (problem (plan, shelf), "never ends"));
}

TEST_CASE ("a brake stops the record and a spinback turns it around", "[plan][compile]")
{
    const Shelf shelf { { .id = 1 }, { .id = 2 } };

    const auto brake = compiled (pairOf ("brake", 64, 1, 1, shelf), shelf);
    const auto& segments = brake.plan->decks[0];
    REQUIRE (segments.size() == 2);
    CHECK (segments[0].pitch == engine::Pitch::keyLocked);
    CHECK (segments[1].pitch == engine::Pitch::vinyl);
    CHECK (segments[0].end == segments[1].start);

    // 1 - x^2 over four beats covers two thirds of them.
    CHECK (beatOn (brake, 0, shelf, 256.001).value() == Approx (256).margin (0.002));
    CHECK (beatOn (brake, 0, shelf, 259.999).value() == Approx (256 + 8.0 / 3).margin (0.01));
    const double late = beatOn (brake, 0, shelf, 259.999).value() - beatOn (brake, 0, shelf, 259.9).value();
    CHECK (late < 0.01);

    const auto spin = compiled (pairOf ("spinback", 64, 1, 1, shelf), shelf);
    CHECK (beatOn (spin, 0, shelf, 259.999).value() == Approx (258 - 4).margin (0.01));
    CHECK (spin.timeline->find (1)->trackBeatAt (259) < 258);

    for (const auto& s : spin.plan->decks[0])
        for (std::size_t i = 1; i < s.anchors.size(); ++i) CHECK (s.anchors[i].setBeat > s.anchors[i - 1].setBeat);
}

TEST_CASE ("the platter slips: at full speed the track is where it would have been", "[plan][compile]")
{
    const Shelf shelf { { .id = 1 } };
    auto plan = alone();
    plan.items[0].lanes = { lane ("platter", "100% 9:-100% 9.3:100%") };
    const auto c = compiled (plan, shelf);
    REQUIRE (c.plan->decks[0].size() == 3);
    CHECK (beatOn (c, 0, shelf, 33).value() == Approx (31).margin (0.01));
    CHECK (beatOn (c, 0, shelf, 35).value() == Approx (35).margin (0.001));
}

TEST_CASE ("tracks are brought to one level before anything else", "[plan][compile]")
{
    const Shelf shelf { { .id = 1, .loudness = -8 }, { .id = 2, .loudness = -18 } };
    auto plan = pairOf ("cut", 64, 0, 0, shelf);
    plan.items[1].gainDb = -1;
    const auto c = compiled (plan, shelf);
    const auto decibels = [] (double gain) { return 20 * std::log10 (gain); };
    CHECK (decibels (c.plan->decks[0].at (0).gain) == Approx (-6).margin (0.01));
    CHECK (decibels (c.plan->decks[1].at (0).gain) == Approx (4).margin (0.01));

    // What somebody adds is on the trim, where a hand can take it.
    CHECK (decibels (valueOn (c, 1, "trim", (Frame) c.plan->tempo.frameAt (300))) == Approx (-1).margin (0.01));
}

TEST_CASE ("steps are over when the beat falls", "[plan][compile]")
{
    const Shelf shelf { { .id = 1 }, { .id = 2 } };
    const auto c = compiled (pairOf ("bass swap", 64, 16, 8, shelf), shelf);
    const Frame at = c.timeline->mixes[0].switchFrame;
    CHECK (valueOn (c, 1, "low", at - 400) == 0);
    CHECK (valueOn (c, 1, "low", at - 200) == 1);
    CHECK (valueOn (c, 0, "low", at) < 0.001);

    // A deck has all its values before it starts, so that the first kick is whole.
    CHECK (valueOn (c, 1, "low", c.timeline->mixes[0].start - 300) == 0);
}

TEST_CASE ("lanes of a track and of its mixes take turns", "[plan][compile]")
{
    const Shelf shelf { { .id = 1 }, { .id = 2 } };
    auto plan = pairOf ("", 64, 16, 8, shelf);
    const auto at = [&] (const Compiled& c, std::string_view name, double bar) { return valueOn (c, 1, name, (Frame) c.plan->tempo.frameAt ((64 + bar) * 4)); };

    // What the mix says last stays, unless the track itself says something.
    plan.mixes[0].inLanes = { lane ("vocals", "off") };
    auto c = compiled (plan, shelf);
    CHECK (at (c, "vocals", 40) == 0);
    CHECK (mentions (all (c.notices), "i2.vocals stays off after x3"));

    plan.items[1].lanes = { lane ("vocals", "0 33:-6") };
    c = compiled (plan, shelf);
    CHECK (at (c, "vocals", 10) == 0);
    CHECK (at (c, "vocals", 17) == 1);
    CHECK (at (c, "vocals", 33) == Approx (0.5012).margin (0.001));

    // An effect stays on the deck no longer than its track.
    plan = pairOf ("echo out", 64, 2, 1, shelf);
    Item third; third.id = 5; third.track = 1;
    plan.items.push_back (third);
    Mix next = plan.mixes[0];
    next.id = 6; next.from = 2; next.to = 5; next.style = "cut"; next.outLanes.clear(); next.inLanes.clear();
    plan.mixes.push_back (next);
    c = compiled (plan, shelf);
    REQUIRE (c.timeline->find (5)->deck == c.timeline->find (1)->deck);
    CHECK (valueOn (c, 0, "echo", c.timeline->find (1)->end) == Approx (0.7));
    CHECK (valueOn (c, 0, "echo", c.timeline->find (5)->start) == 0);
}

TEST_CASE ("layers lie on a deck of their own with the stems they need", "[plan][compile]")
{
    const Shelf shelf { { .id = 1 }, { .id = 2 }, { .id = 3 }, { .id = 4, .hasStems = false } };
    auto plan = pairOf ("bass swap", 96, 16, 8, shelf);
    Layer voice;
    voice.id = 7; voice.over = 1; voice.atBar = 90; voice.track = 3; voice.inBar = 32; voice.bars = 16; voice.stems = maskOf (Stem::vocals);
    voice.semitones = -2;
    plan.layers = { voice };

    auto c = compiled (plan, shelf);
    const auto place = *c.timeline->find (7);
    CHECK (place.isLayer);
    CHECK (place.deck == 2);
    CHECK (place.startBeat == 360);
    CHECK (place.endBeat == 424);
    CHECK (beatOn (c, 2, shelf, 361).value() == Approx (129));
    CHECK (valueOn (c, 2, "drums", place.start) == 0);
    CHECK (valueOn (c, 2, "vocals", place.start) == 1);
    CHECK (valueOn (c, 2, "key", place.start) == -2);

    // Without stems the low end goes, and the plan says so.
    plan.layers[0].track = 4;
    c = compiled (plan, shelf);
    CHECK (valueOn (c, 2, "low", place.start) == 0);
    CHECK (mentions (all (c.notices), "t4 has no stems"));

    // Shortening the track below doesn't break the plan.
    plan.mixes[0].atBar = 64;
    c = compiled (plan, shelf);
    CHECK (c.timeline->find (7) == nullptr);
    CHECK (mentions (all (c.notices), "l7 isn't heard"));
}

TEST_CASE ("hits start on a bar, and risers end there", "[plan][compile]")
{
    const Shelf shelf { { .id = 1 } };
    auto plan = alone();
    plan.hits = { { 5, 1, 16, "impact", -6, false, {} }, { 6, 1, 16, "riser", 0, true, {} }, { 7, 1, 500, "impact", 0, false, {} }, { 8, 1, 4, "nothing", 0, false, {} } };
    const auto c = compiled (plan, shelf);
    REQUIRE (c.plan->hits.size() == 2);
    const Frame bar = std::llround (c.plan->tempo.frameAt (64));
    CHECK (c.plan->hits[0].at + c.plan->hits[0].length == bar);
    CHECK (c.plan->hits[1].at == bar);
    CHECK (c.plan->hits[1].gain == Approx (0.5012).margin (0.001));
    CHECK (mentions (all (c.notices), "h7 isn't heard"));
    CHECK (mentions (all (c.notices), "no sample 'nothing'"));
}

TEST_CASE ("decks take turns, respect hands and run out", "[plan][compile]")
{
    const Shelf shelf { { .id = 1 }, { .id = 2 } };
    SetPlan plan;
    for (int i = 0; i < 4; ++i) { Item item; item.id = i + 1; item.track = i % 2 + 1; item.outBar = 32; plan.items.push_back (item); }

    const auto decksOf = [&] (const CompileOptions& o)
    {
        const auto c = compiled (plan, shelf, o);
        std::vector<int> decks;
        for (const auto& p : c.timeline->places) decks.push_back (p.deck);
        return decks;
    };

    auto options = withSound();
    CHECK (decksOf (options) == std::vector { 0, 1, 0, 1 });
    options.takenDecks = 0b10;
    CHECK (decksOf (options) == std::vector { 0, 2, 0, 2 });

    options = withSound();
    options.decks = 2;
    Layer layer;
    layer.id = 9; layer.over = 1; layer.atBar = 31; layer.track = 1; layer.bars = 4;
    plan.layers = { layer };
    CHECK (mentions (problem (plan, shelf, options), "no free deck for"));
}

TEST_CASE ("without sound there is still a timeline", "[plan][compile]")
{
    const Shelf shelf { { .id = 1 }, { .id = 2 } };
    const auto plan = pairOf ("bass swap", 96, 16, 8, shelf);

    const auto nothing = compiled (plan, shelf, {});
    CHECK (nothing.timeline->places.size() == 2);
    CHECK (nothing.notLoaded == std::vector<TrackId> { 1, 2 });

    // The engine keeps the first one going from where the second is missing.
    CompileOptions half;
    half.asset = [] (TrackId id) { return id == 1 ? silence (44100 * 600) : nullptr; };
    const auto c = compiled (plan, shelf, half);
    CHECK (c.notLoaded == std::vector<TrackId> { 2 });
    CHECK (c.plan->plannedUntil == c.timeline->find (2)->start);
}

TEST_CASE ("errors say who is wrong and why", "[plan][compile]")
{
    const Shelf shelf { { .id = 1 }, { .id = 2 } };
    const auto good = pairOf ("bass swap", 96, 16, 8, shelf);

    auto plan = good;
    plan.items[1].track = 77;
    CHECK (mentions (problem (plan, shelf), "i2 plays t77, which isn't in the library"));

    plan = good;
    plan.mixes[0].atBar = 200;
    CHECK (mentions (problem (plan, shelf), "x3 begins at bar 201 of i1, which isn't heard: it ends at 129"));

    plan = good;
    plan.items[0].inBar = 100;
    CHECK (mentions (problem (plan, shelf), "entered later, at 101"));

    plan = good;
    plan.mixes[0].outLanes.push_back ({ "vox", { 1, {} }, false });
    CHECK (mentions (problem (plan, shelf), "x3.out: no lane 'vox'"));

    plan = good;
    plan.mixes[0].to = 1;
    CHECK (mentions (problem (plan, shelf), "x3 goes from i1 to i1"));

    plan = good;
    plan.items[0].loops = { { 8, 0, 4 } };
    CHECK (mentions (problem (plan, shelf), "loop at bar 9"));
}

TEST_CASE ("notices tell what would be a waste of time to render", "[plan][compile]")
{
    const std::vector<BeatSpan> song { { 0, 500 } };
    const Shelf shelf { { .id = 1, .vocals = song }, { .id = 2, .key = "Bbm", .vocals = song } };

    auto plan = pairOf ("bass swap", 96, 16, 8, shelf);
    CHECK (all (compiled (plan, shelf).notices).empty());

    plan = pairOf ("", 97, 16, 8, shelf);
    auto notices = all (compiled (plan, shelf).notices);
    INFO (notices);
    CHECK (mentions (notices, "bar 106 of i1, where no phrase starts; the nearest is at 105"));
    CHECK (mentions (notices, "both sing from bar 1 to 17 of x3"));
    CHECK (mentions (notices, "both basses play from bar 1 to 17 of x3"));
    CHECK (mentions (notices, "Am and Bbm sound together"));

    plan.mixes[0].intended = { "vocal clash", "bass clash", "key clash" };
    CHECK (! mentions (all (compiled (plan, shelf).notices), "both"));

    plan = pairOf ("", 120, 16, 8, shelf);
    CHECK (mentions (all (compiled (plan, shelf).notices), "i1 is over at bar 9 of x3"));
}
}
