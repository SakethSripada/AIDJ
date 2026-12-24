#include "Invented.h"
#include "plan/Notation.h"
#include <algorithm>
#include <array>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

namespace aidj::plan::test
{
using Catch::Approx;

namespace
{
/** What the mixer makes of a deck at a frame, without looking at the sound. */
struct DeckLevels
{
    double bass = 0, kick = 0, loudest = 0;
};

DeckLevels levelsAt (const Compiled& c, int deck, bool hasStems, Frame frame)
{
    const auto& segments = c.plan->decks[(std::size_t) deck];
    if (std::none_of (segments.begin(), segments.end(), [&] (auto& s) { return frame >= s.start && frame < s.end; })) return {};

    const auto value = [&] (std::string_view lane) { return valueOn (c, deck, lane, frame); };
    const auto stem = [&] (std::string_view lane) { return hasStems ? value (lane) : 1.0; };
    const double fader = value ("vol"), low = value ("highpass") > 200 ? 0 : value ("low"), mid = value ("mid"), high = value ("high");
    const double music = std::max ({ stem ("melody"), stem ("vocals"), stem ("drums") });

    DeckLevels l;
    l.bass = fader * low * stem ("bass");
    l.kick = fader * low * stem ("drums");
    l.loudest = fader * std::max ({ low * std::max (stem ("bass"), stem ("drums")), mid * music, high * music });
    return l;
}

/** The longest time in beats in which something is true without a break. */
struct Longest
{
    double now = 0, most = 0;
    void add (bool isTrue, double beats)    { now = isTrue ? now + beats : 0; most = std::max (most, now); }
};

double kindOf (const Compiled& c, const Timeline::MixPlace& m)     { return c.plan->tempo.beatAt ((double) m.end) - m.startBeat; }

std::string written (const Mix& mix)
{
    std::string text;
    for (const auto& l : mix.outLanes) text += "out." + print (l) + "\n";
    for (const auto& l : mix.inLanes) text += "in." + print (l) + "\n";
    return text;
}

Mix styled (std::string style, const Shelf& shelf, double bars = 0, double atBar = 96, double inBar = 0)
{
    const auto* s = findStyle (style);
    REQUIRE (s != nullptr);
    if (bars == 0) bars = s->usualBars;
    return pairOf (std::move (style), atBar, bars, bars * s->switchAt, shelf, inBar).mixes[0];
}

std::string laneText (const std::vector<Lane>& lanes, std::string_view name)
{
    for (const auto& l : lanes) if (l.param == name) return print (l);
    return "";
}

void checkInvariants (const Style& style, const Shelf& shelf, double bars, double atBar)
{
    const auto plan = pairOf (std::string (style.name), atBar, bars, bars * style.switchAt, shelf, 8);
    INFO (written (plan.mixes[0]));
    const auto c = compiled (plan, shelf);
    const auto& mix = c.timeline->mixes.at (0);
    const bool stemsOut = shelf.find (1)->hasStems, stemsIn = shelf.find (2)->hasStems;
    const int out = c.timeline->find (1)->deck, in = c.timeline->find (2)->deck;
    REQUIRE (out != in);

    Longest twoBasses, twoKicks, gap;
    constexpr double step = 0.125;

    for (double beat = mix.startBeat - 8; beat < mix.endBeat + 8; beat += step)
    {
        const auto frame = (Frame) c.plan->tempo.frameAt (beat + step / 2);
        const auto a = levelsAt (c, out, stemsOut, frame), b = levelsAt (c, in, stemsIn, frame);
        twoBasses.add (std::min (a.bass, b.bass) > 0.4, step);
        twoKicks.add (std::min (a.kick, b.kick) > 0.4, step);
        gap.add (std::max (a.loudest, b.loudest) < 0.1, step);
    }

    CHECK (twoBasses.most <= 1);
    CHECK (twoKicks.most <= 1);
    CHECK (gap.most <= 1);

    // The old track has gone by itself before its deck stops, unless both change on the same beat.
    const auto last = levelsAt (c, out, stemsOut, c.timeline->find (1)->end - 2);
    CHECK ((bars == 0 || last.loudest < 0.06));

    // The new one has its whole sound from the end of the mix on.
    const auto after = (Frame) c.plan->tempo.frameAt (mix.endBeat + 4);
    for (const auto& lane : c.plan->lanes)
        if (lane.id.scope == in && lane.id.index != (int) engine::DeckParam::trim)
        {
            const auto name = printedName (lane.id);
            INFO (name);
            CHECK (valueOn (c, in, name, after) == Approx (engine::infoFor (lane.id).defaultValue));
        }

    for (const auto* lanes : { &plan.mixes[0].outLanes, &plan.mixes[0].inLanes })
        for (const auto& lane : *lanes)
        {
            CHECK (lane.isFromStyle);
            CHECK (printedLaneName (lane.param) == lane.param);
            const auto again = parseLane (lane.param, print (lane.curve, *findLaneInfo (lane.param)));
            CHECK (again);
        }

    CHECK (c.plan->plannedUntil == c.timeline->end);
    CHECK (kindOf (c, mix) == Approx (bars * 4).margin (0.001));
}
}

TEST_CASE ("every style works on every kind of pair", "[plan][style]")
{
    const std::vector<BeatSpan> nobody {}, busy { { 0, 60 }, { 64, 124 }, { 128, 250 }, { 256, 380 }, { 384, 500 } };

    for (const auto& style : styles())
        for (const bool stemsOut : { false, true })
            for (const bool stemsIn : { false, true })
                for (const bool sing : { false, true })
                    for (const auto* key : { "Em", "F#m" })
                        for (const double bpm : { 120.0, 123.0, 129.0, 150.0 })
                            for (const double length : { 1.0, 0.5, 2.0 })
                            {
                                const Shelf shelf { { .id = 1, .bpm = 120, .hasStems = stemsOut, .vocals = sing ? busy : nobody },
                                                    { .id = 2, .bpm = bpm, .hasStems = stemsIn, .key = key, .vocals = sing ? busy : nobody } };
                                const double bars = std::max (style.shortestBars, style.usualBars * length);
                                INFO (style.name << ", " << bars << " bars, stems " << stemsOut << stemsIn << ", voices " << sing << ", " << key << ", " << bpm << " BPM");
                                checkInvariants (style, shelf, bars, 64);
                            }
}

TEST_CASE ("a track that is over too early is looped to the end of the mix", "[plan][style]")
{
    const Shelf shelf { { .id = 1, .bars = 101 }, { .id = 2 } };

    for (const auto& style : styles())
    {
        INFO (style.name);
        checkInvariants (style, shelf, std::max (style.shortestBars, style.usualBars), 96);
    }

    // 5 bars are left, so bar 1 to 4 of them go round.
    CHECK (laneText (styled ("bass swap", shelf).outLanes, "loop") == "loop = 16");
    CHECK (laneText (styled ("bass swap", shelf, 16, 92).outLanes, "loop") == "loop = off 5:16");
}

TEST_CASE ("a bass swap hands the low end over on the switch", "[plan][style]")
{
    const Shelf shelf { { .id = 1 }, { .id = 2, .key = "Em" } };
    const auto mix = styled ("bass swap", shelf);
    CHECK (laneText (mix.outLanes, "low") == "low = 0 8.4-9:off");
    CHECK (laneText (mix.inLanes, "low") == "low = off 9:0");
    CHECK (laneText (mix.outLanes, "melody").empty());
    CHECK (laneText (mix.outLanes, "vocals").empty());
}

TEST_CASE ("styles look at voices, keys and stems", "[plan][style]")
{
    const std::vector<BeatSpan> song { { 0, 500 } };

    const Shelf singing { { .id = 1, .vocals = song }, { .id = 2, .vocals = song } };
    CHECK (laneText (styled ("bass swap", singing).inLanes, "vocals") == "vocals = off 9:0");
    CHECK (laneText (styled ("bass swap", singing).outLanes, "vocals") == "vocals = 0 8.4-9:off");
    CHECK (laneText (styled ("echo out", singing).outLanes, "echo.feedback") == "echo.feedback = 35%");

    const Shelf clashing { { .id = 1 }, { .id = 2, .key = "Bbm" } };
    CHECK (laneText (styled ("bass swap", clashing).inLanes, "melody") == "melody = off 9:0");

    const Shelf clashingWithoutStems { { .id = 1, .hasStems = false }, { .id = 2, .hasStems = false, .key = "Bbm" } };
    const auto mix = styled ("bass swap", clashingWithoutStems);
    CHECK (laneText (mix.inLanes, "melody").empty());
    CHECK (laneText (mix.inLanes, "mid") == "mid = -15 9:0");

    // A shift that was chosen to make them fit counts.
    auto plan = pairOf ("bass swap", 96, 16, 8, clashing);
    plan.items[1].semitones = -1;
    REQUIRE (applyStyle (plan.mixes[0], plan, clashing));
    CHECK (laneText (plan.mixes[0].inLanes, "melody").empty());
}

TEST_CASE ("a voice comes in with its line and not in the middle of it", "[plan][style]")
{
    // The new voice begins a line one bar before the switch, when the old one has just finished.
    const Shelf shelf { { .id = 1, .vocals = { { 96 * 4, 96 * 4 + 24 } } }, { .id = 2, .vocals = { { 0, 16 }, { 28, 60 } } } };
    CHECK (laneText (styled ("bass swap", shelf).inLanes, "vocals") == "vocals = off 8:0");
}

TEST_CASE ("lanes by hand survive their style", "[plan][style]")
{
    const Shelf shelf { { .id = 1 }, { .id = 2 } };
    auto plan = pairOf ("bass swap", 96, 16, 8, shelf);
    auto& mix = plan.mixes[0];

    const auto byHand = parseLane ("lows", "0 13:off");
    std::erase_if (mix.outLanes, [] (auto& l) { return l.param == "low"; });
    mix.outLanes.push_back (*byHand);
    mix.bars = 32;
    mix.switchBar = 16;
    REQUIRE (applyStyle (mix, plan, shelf));

    CHECK (laneText (mix.outLanes, "low") == "low = 0 13:off");
    CHECK (std::count_if (mix.outLanes.begin(), mix.outLanes.end(), [] (auto& l) { return l.param == "low"; }) == 1);
    CHECK (laneText (mix.inLanes, "low") == "low = off 17:0");

    // Another style takes everything of the old one away, and none leaves only what somebody wrote.
    mix.style = "cut";
    REQUIRE (applyStyle (mix, plan, shelf));
    CHECK (laneText (mix.outLanes, "high").empty());
    mix.style.clear();
    REQUIRE (applyStyle (mix, plan, shelf));
    CHECK (mix.outLanes.size() == 1);
    CHECK (mix.inLanes.empty());
}

TEST_CASE ("styles are found by what people call them", "[plan][style]")
{
    CHECK (findStyle ("Bass Swap") == &styles()[0]);
    CHECK (findStyle ("bass-swap") == &styles()[0]);
    CHECK (findStyle ("relay")->name == "stem relay");
    CHECK (findStyle ("cut")->name == "cut");
    CHECK (findStyle ("drop") == nullptr);
    CHECK (findStyle ("") == nullptr);

    const Shelf shelf { { .id = 1 }, { .id = 2 } };
    auto plan = pairOf ("bass swap", 96, 16, 8, shelf);
    plan.mixes[0].style = "smooth operator";
    CHECK (applyStyle (plan.mixes[0], plan, shelf).error().message.find ("bass swap") != std::string::npos);
    plan.mixes[0].style = "long blend";
    plan.mixes[0].bars = 4;
    CHECK (applyStyle (plan.mixes[0], plan, shelf).error().message.find ("at least 8 bars") != std::string::npos);
}
}
