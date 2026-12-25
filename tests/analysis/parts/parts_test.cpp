#include "Arrangement.h"
#include "analysis/parts/Parts.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace spritz;
using namespace spritz::analysis;
using Catch::Matchers::WithinAbs;

namespace
{
using Kind = Section::Kind;

const Layer intro { 16, true, true }, verse { 16, true, true, true, 0.08f }, breakdown { 16, false, false, false, 0.15f },
            build { 8, false, true, false, 0.15f, 0.2f }, drop { 16, true, true, true, 0.4f, 0 }, outro { 16, true, true };

TrackAnalysis partsOf (const Audio& sound, const BeatGrid& grid, const Stems* stems = nullptr)
{
    TrackAnalysis track;
    track.grid = grid;
    REQUIRE (findParts (sound, {}, stems, {}, track));
    return track;
}

const Section& at (const TrackAnalysis& track, int bar)
{
    const auto* found = &track.sections.front();
    for (const auto& section : track.sections)
        if (section.bar <= bar) found = &section;
    return *found;
}
}

TEST_CASE ("Sections of a track are found where they change and named by what plays")
{
    const auto track = partsOf (play ({ intro, breakdown, build, drop, outro }, 0.5), testGrid (0.5));

    CHECK (track.bars == 72);
    CHECK_THAT (track.audibleStart, WithinAbs (0.5, 0.01));
    CHECK_THAT (track.audibleEnd, WithinAbs (0.5 + 72 * testBar, 0.5));

    CHECK (at (track, 4).kind == Kind::intro);
    CHECK (at (track, 20).kind == Kind::breakdown);
    CHECK (at (track, 36).kind == Kind::build);
    CHECK (at (track, 44).kind == Kind::drop);
    CHECK (at (track, 66).kind == Kind::outro);
    CHECK (at (track, 44).bar == 40);
    CHECK (at (track, 20).bar == 16);

    CHECK (at (track, 44).hasDrums);
    CHECK (at (track, 44).hasBass);
    CHECK_FALSE (at (track, 20).hasDrums);
    CHECK_FALSE (at (track, 20).hasBass);
    CHECK_FALSE (at (track, 44).hasVocals);
    CHECK (at (track, 44).energy > at (track, 20).energy + 2);
}

TEST_CASE ("Sections cover the track without gaps, and phrases start with them")
{
    const auto track = partsOf (play ({ intro, breakdown, build, drop, outro }), testGrid());

    int bar = 0;
    for (const auto& section : track.sections)
    {
        CHECK (section.bar == bar);
        CHECK (section.bars > 0);
        CHECK (section.energy >= 1);
        CHECK (section.energy <= 10);
        CHECK (section.confidence >= 0);
        CHECK (section.confidence <= 1);
        CHECK (std::ranges::count (track.phrases, section.bar) == 1);
        bar += section.bars;
    }

    CHECK (bar == track.bars);
    CHECK (std::ranges::is_sorted (track.phrases));
    CHECK (track.barEnergy.size() == (std::size_t) track.bars);
    REQUIRE (track.stemActivity.size() == numStems);
    for (const auto& row : track.stemActivity) CHECK (row.size() == (std::size_t) track.bars);
    CHECK (track.stemActivityIsEstimated);
}

TEST_CASE ("A verse before the first drop isn't called a drop")
{
    const auto track = partsOf (play ({ verse, breakdown, build, drop, outro }), testGrid());
    CHECK (at (track, 8).kind != Kind::drop);
    CHECK (at (track, 44).kind == Kind::drop);
}

TEST_CASE ("The energy of a track doesn't depend on how long its intro is, and grows with what plays")
{
    auto longIntro = intro;
    longIntro.bars = 32;
    const auto full = partsOf (play ({ intro, drop, outro }), testGrid()), later = partsOf (play ({ longIntro, drop, outro }), testGrid());
    const auto calm = partsOf (play ({ breakdown, breakdown }), testGrid());

    CHECK_THAT (full.energy, WithinAbs (later.energy, 0.3));
    CHECK (full.energy > calm.energy + 2);
}

TEST_CASE ("With stems, the activity of each and the vocals are measured on them")
{
    const auto sound = play ({ intro, drop, outro });
    Stems stems;
    for (auto& stem : stems)
    {
        stem.sampleRate = sound.sampleRate;
        for (auto& channel : stem.channels) channel.resize (sound.frames());
    }
    stems[(std::size_t) Stem::drums] = sound;

    // A voice from beat 72 to 80 with a short breath, and another from beat 96 to 100.
    const auto grid = testGrid();
    const auto sing = [&] (double from, double to)
    {
        for (auto n = (std::size_t) (grid.secondsAt (from) * testRate); n < (std::size_t) (grid.secondsAt (to) * testRate); ++n)
            for (auto& channel : stems[(std::size_t) Stem::vocals].channels) channel[n] = 0.3f * (float) std::sin (0.06 * (double) n);
    };
    sing (72, 75);
    sing (75.8, 80);
    sing (96, 100);

    const auto track = partsOf (sound, grid, &stems);
    CHECK_FALSE (track.stemActivityIsEstimated);
    REQUIRE (track.vocals.size() == 2);
    CHECK_THAT (track.vocals[0].start, WithinAbs (72, 0.25));
    CHECK_THAT (track.vocals[0].end, WithinAbs (80, 0.25));
    CHECK_THAT (track.vocals[1].start, WithinAbs (96, 0.25));
    CHECK_THAT (track.vocals[1].end, WithinAbs (100, 0.25));

    const auto& vocals = track.stemActivity[(std::size_t) Stem::vocals];
    CHECK (vocals[18] > 0.8f);
    CHECK (vocals[19] > 0.8f);
    CHECK (vocals[24] > 0.8f);
    CHECK (vocals[10] == 0);
    CHECK (vocals[30] == 0);
    CHECK (std::ranges::all_of (track.stemActivity[(std::size_t) Stem::bass], [] (float a) { return a == 0; }));
}

TEST_CASE ("What is too quiet to be a voice makes no vocal phrases")
{
    const auto sound = play ({ intro, drop });
    Stems stems;
    for (auto& stem : stems) stem = sound;
    for (auto& channel : stems[(std::size_t) Stem::vocals].channels)
        for (auto& x : channel) x *= 0.02f;

    const auto track = partsOf (sound, testGrid(), &stems);
    CHECK (track.vocals.empty());
}

TEST_CASE ("Silence, a single sound and less than a bar have parts too")
{
    Audio silence;
    silence.sampleRate = testRate;
    for (auto& channel : silence.channels) channel.resize (100000);
    const auto nothing = partsOf (silence, testGrid());
    CHECK (nothing.bars == 0);
    CHECK (nothing.sections.empty());
    CHECK (nothing.audibleEnd == 0);

    CHECK (partsOf ({}, testGrid()).bars == 0);

    auto click = silence;
    click.channels[0][50] = 0.5f;
    const auto once = partsOf (click, testGrid());
    CHECK (once.bars == 1);
    CHECK (once.sections.size() == 1);

    auto brief = drop;
    brief.bars = 1;
    auto half = play ({ brief });
    for (auto& channel : half.channels) channel.resize (channel.size() / 2);
    CHECK (partsOf (half, testGrid()).bars == 1);
}
