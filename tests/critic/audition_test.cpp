#include "Band.h"
#include "MixMaker.h"
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

/** What the critic says about mixes that are fine and about ones that are broken in one way. */
namespace spritz::critic::test
{
namespace
{
constexpr double around = 4;

Audition listen (const Band& band, const MixSketch& sketch)
{
    auto heard = audition (requestFor (sketch, band, around), band.sources());
    INFO ((heard ? std::string() : heard.error().message));
    REQUIRE (heard);
    return *heard;
}

std::string problems (const Report& report)
{
    std::string text;
    for (const auto& f : report.findings)
        if (f.level != Finding::Level::fine) text += f.id + ": " + f.text + " -> " + f.advice + "\n";
    return text;
}

Finding::Level levelOf (const Report& report, std::string_view id)
{
    const auto* f = find (report, id);
    return f != nullptr ? f->level : Finding::Level::fine;
}

/** The drop of one song ends where that of the other begins. */
MixSketch drops (std::string style = "bass swap")   { return { "a", "b", std::move (style), 44, 4, 8, 4 }; }
MixSketch plainDrops()                              { return { "a", "b", "", 36, 36, 8, 4, { "out.low = 0 5:off", "in.low = off 5:0", "out.vol = 0 5-9:off" } }; }
}

TEST_CASE ("a clean mix has no findings", "[critic]")
{
    const Band band ({ { .name = "a", .bpm = 125 }, { .name = "b", .bpm = 126, .root = 4 } });

    for (const auto* style : { "bass swap", "short blend", "echo out", "drums only", "cut" })
    {
        auto sketch = drops (style);
        if (sketch.style == "echo out") sketch = { "a", "b", "echo out", 47, 7, 2, 1 };
        if (sketch.style == "cut") sketch = { "a", "b", "cut", 48, 8, 0, 0 };
        const auto heard = listen (band, sketch);
        INFO (style << "\n" << problems (heard.report));
        CHECK (problems (heard.report).empty());
        CHECK (heard.report.score > 90);
        CHECK (heard.report.mix == 3);
    }
}

TEST_CASE ("a layer is judged together with what lies under it", "[critic]")
{
    const Band band ({ { .name = "a", .bpm = 125 }, { .name = "b", .bpm = 126, .root = 4, .hasStems = true }, { .name = "c", .bpm = 126, .root = 1 } });
    const auto layered = [&] (const char* track, StemMask stems, float gain)
    {
        auto request = requestFor (drops(), band, around);
        plan::Layer layer;
        layer.id = 9;
        layer.over = 1;
        layer.atBar = 16;
        layer.track = band.id (track);
        layer.inBar = 16;
        layer.bars = 8;
        layer.stems = stems;
        layer.gainDb = gain;
        request.plan.layers = { layer };
        request.plan.nextId = 10;
        request.spot = Spot { 0, 9 };
        const auto heard = audition (request, band.sources());
        INFO ((heard ? std::string() : heard.error().message));
        REQUIRE (heard);
        CHECK (heard->report.mix == 0);
        CHECK (heard->report.energyPerBar.size() == 16);
        return heard->report;
    };

    const auto whole = layered ("b", allStems, 0);
    INFO (problems (whole));
    CHECK (levelOf (whole, "bass clash") == Finding::Level::fault);
    CHECK (find (whole, "bass clash")->advice.find ("l9.low") != std::string::npos);
    CHECK (find (whole, "phrase offset") == nullptr);

    const auto faint = layered ("b", allStems, -24);
    REQUIRE (find (faint, "balance") != nullptr);
    CHECK (find (faint, "balance")->level != Finding::Level::fine);
    CHECK (find (faint, "balance")->advice.find ("l9.gain = -") != std::string::npos);

    CHECK (find (layered ("b", maskOf (Stem::vocals), 0), "beat offset") == nullptr);       // a singer has no beat to miss

    auto nobody = requestFor (drops(), band, around);
    nobody.spot = Spot { 0, 9 };
    CHECK (audition (nobody, band.sources()).error().message == "there is no layer l9");
}

TEST_CASE ("beats that don't meet are heard, whatever the grids say", "[critic]")
{
    for (const double error : { 0.030, -0.045 })
    {
        const Band band ({ { .name = "a" }, { .name = "b", .bpm = 126, .root = 4, .gridError = error } });
        const auto heard = listen (band, drops());
        const auto* f = find (heard.report, "beat offset");
        INFO (problems (heard.report));
        REQUIRE (f != nullptr);
        CHECK (f->level == Finding::Level::fault);

        // A grid that is late makes the engine play the track early.
        CHECK (f->value == Catch::Approx (-error * 1000).margin (5));
        CHECK (heard.report.hasFault());
    }

    const Band good ({ { .name = "a" }, { .name = "b", .bpm = 126, .root = 4 } });
    const auto heard = listen (good, drops());
    REQUIRE (find (heard.report, "beat offset") != nullptr);
    CHECK (std::abs (find (heard.report, "beat offset")->value) < 3);
}

TEST_CASE ("bars and phrases have to start together", "[critic]")
{
    const Band band ({ { .name = "a" }, { .name = "b", .root = 4 } });

    auto late = drops();
    late.in += 0.25;
    const auto beat = listen (band, late);
    CHECK (levelOf (beat.report, "downbeat offset") == Finding::Level::fault);
    CHECK (find (beat.report, "downbeat offset")->advice == "enter it at bar 5 instead of 5.2");

    auto early = drops();
    early.at -= 3;
    const auto phrase = listen (band, early);
    const auto* f = find (phrase.report, "phrase offset");
    REQUIRE (f != nullptr);
    CHECK (f->level == Finding::Level::fault);
    CHECK (f->value == Catch::Approx (3));
    CHECK (f->advice == "begin the mix at bar 45 of i1 instead of 42");

    const Band wrong ({ { .name = "a" }, { .name = "b", .root = 4, .downbeatError = 1 } });
    CHECK (levelOf (listen (wrong, drops()).report, "downbeat offset") != Finding::Level::fine);
}

TEST_CASE ("two low ends are a clash, and none is a gap", "[critic]")
{
    const Band band ({ { .name = "a" }, { .name = "b", .root = 4 } });

    auto both = plainDrops();
    both.lanes = { "out.vol = 0 5-9:off" };
    const auto clash = listen (band, both);
    const auto* f = find (clash.report, "bass clash");
    INFO (problems (clash.report));
    REQUIRE (f != nullptr);
    CHECK (f->level == Finding::Level::fault);
    CHECK (f->startBar == Catch::Approx (0).margin (0.3));
    CHECK (f->advice.find ("in.low off until 5") != std::string::npos);

    auto none = plainDrops();
    none.at = none.in = 32;
    none.bars = 16;
    none.change = 8;
    none.lanes = { "out.low = off", "in.low = off 9:0", "out.vol = 0 9-13:off" };
    const auto gap = listen (band, none);
    INFO (problems (gap.report));
    REQUIRE (find (gap.report, "bass gap") != nullptr);
    CHECK (find (gap.report, "bass gap")->level == Finding::Level::fault);
    CHECK (find (gap.report, "bass gap")->value == Catch::Approx (32).margin (2));
}

TEST_CASE ("notes a semitone apart clash, and a fifth apart they don't", "[critic]")
{
    const Band band ({ { .name = "a" }, { .name = "b", .root = 4 }, { .name = "wrong", .root = 10 } });
    auto sketch = plainDrops();
    CHECK (levelOf (listen (band, sketch).report, "key clash") == Finding::Level::fine);

    sketch.to = "wrong";
    const auto heard = listen (band, sketch);
    INFO (problems (heard.report));
    CHECK (levelOf (heard.report, "key clash") == Finding::Level::fault);

    // The styles know better: they never let both melodies play.
    CHECK (levelOf (listen (band, { "a", "wrong", "bass swap", 36, 36, 8, 4 }).report, "key clash") == Finding::Level::fine);
}

TEST_CASE ("two voices at once are found, with stems and without", "[critic]")
{
    for (const bool stems : { true, false })
    {
        const Band band ({ { .name = "a", .vocals = { { 144, 160 }, { 168, 176 } }, .hasStems = stems }, { .name = "b", .root = 4, .vocals = { { 152, 176 } }, .hasStems = stems } });
        const auto heard = listen (band, plainDrops());
        const auto* f = find (heard.report, "vocal clash");
        INFO (problems (heard.report));
        REQUIRE (f != nullptr);
        CHECK (f->level == Finding::Level::fault);

        // Beats 8 to 16, and after the gap a little more while the old one fades.
        CHECK (f->startBar == Catch::Approx (2).margin (0.3));
        CHECK (f->advice.find (stems ? "in.vocals off until 5" : "in.mid to -15 until 5") != std::string::npos);
        CHECK (levelOf (listen (band, { "a", "b", "bass swap", 36, 4, 8, 4 }).report, "vocal clash") == Finding::Level::fine);
    }
}

TEST_CASE ("a line isn't cut off in the middle", "[critic]")
{
    const Band band ({ { .name = "a", .vocals = { { 180, 198 } } }, { .name = "b", .root = 4 } });
    const auto cut = listen (band, { "a", "b", "cut", 48, 8, 0, 0 });
    INFO (problems (cut.report));
    CHECK (levelOf (cut.report, "voice cut") == Finding::Level::fault);

    // An echo takes the last words with it.
    CHECK (levelOf (listen (band, { "a", "b", "echo out", 47, 7, 2, 1 }).report, "voice cut") == Finding::Level::fine);
}

TEST_CASE ("levels: steps, holes, silence, heat and dead stops", "[critic]")
{
    const Band band ({ { .name = "a" }, { .name = "b", .root = 4 } });
    const auto check = [&] (std::string_view id, MixSketch sketch)
    {
        const auto heard = listen (band, sketch);
        INFO (id << "\n" << problems (heard.report));
        CHECK (levelOf (heard.report, id) == Finding::Level::fault);
    };

    auto loud = plainDrops(), quiet = loud, hole = loud, silent = loud, hot = loud, dead = loud;
    // In a blend the new track already plays, so only a cut shows the whole step.
    loud = { "a", "b", "cut", 36, 36, 0, 0 };
    loud.gainOut = -6;
    check ("loudness step", loud);
    quiet.gainIn = -7;
    check ("loudness step", quiet);
    hole.lanes = { "out.vol = 0 2-3:-24", "in.vol = -24 6-7:0", "in.low = off 5:0" };
    check ("energy hole", hole);
    silent.lanes = { "out.vol = 0 4:off", "in.vol = off 5:0" };
    check ("silence", silent);
    hot.gainIn = hot.gainOut = 14;
    check ("clipping", hot);
    dead.lanes = { "out.low = 0 5:off", "in.low = off 5:0", "out.vol = 0 7:off", "in.vol = -6" };
    check ("cut tail", dead);
}

TEST_CASE ("a drop after a quiet part isn't a step", "[critic]")
{
    const Band band ({ { .name = "a" }, { .name = "b", .root = 4 } });
    const auto heard = listen (band, { "a", "b", "cut", 32, 32, 0, 0 });
    INFO (problems (heard.report));
    CHECK (levelOf (heard.report, "loudness step") == Finding::Level::fine);

    // The bars before are the break, the ones after the drop.
    const auto& energy = heard.report.energyPerBar;
    REQUIRE (energy.size() == 8);
    CHECK (heard.firstBar == -4);
    CHECK (energy[5] > energy[1] + 3);
    CHECK (std::all_of (energy.begin(), energy.end(), [] (float x) { return x >= 1 && x <= 10; }));
}

TEST_CASE ("what is on purpose is no fault", "[critic]")
{
    const Band band ({ { .name = "a" }, { .name = "b", .root = 4 } });
    auto sketch = plainDrops();
    sketch.lanes = { "out.vol = 0 5-9:off" };
    sketch.gainIn = sketch.gainOut = -4;                // room for both low ends below the limiter
    auto request = requestFor (sketch, band, around);
    const auto before = audition (request, band.sources());
    request.plan.mixes[0].intended = { "bass clash", "loudness step", "mud" };
    const auto after = audition (request, band.sources());
    REQUIRE (before);
    REQUIRE (after);

    CHECK (before->report.hasFault());
    INFO (problems (after->report));
    CHECK_FALSE (after->report.hasFault());
    CHECK (find (after->report, "bass clash")->isIntended);
    CHECK (after->report.score > before->report.score);
}

TEST_CASE ("an audition can be stopped, keeps its sound, and says what it lacks", "[critic]")
{
    const Band band ({ { .name = "a" }, { .name = "b", .root = 4 } });
    auto request = requestFor (plainDrops(), band, 2);
    request.keepAudio = true;

    double last = 0;
    const auto heard = audition (request, band.sources(), [&] (double part) { CHECK (part >= last); last = part; return true; });
    REQUIRE (heard);
    CHECK (last == 1);
    CHECK (heard->audio.master[0].size() == Catch::Approx (12 * 2 * 44100).margin (2));     // 12 bars at 120
    CHECK (heard->firstBar == -2);

    const auto stopped = audition (request, band.sources(), [] (double) { return false; });
    CHECK_FALSE (stopped);

    request.spot = 9;
    CHECK (audition (request, band.sources()).error().message == "there is no mix x9");
    request.spot = 3;
    const Sources mute { band, [] (TrackId) { return AssetRef(); }, {} };
    CHECK (audition (request, mute).error().message == "the sound of t1 can't be loaded");
}
}
