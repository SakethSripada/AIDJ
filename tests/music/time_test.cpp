#include "music/BeatGrid.h"
#include "music/TempoMap.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <random>

using namespace spritz;

TEST_CASE ("A steady grid places beats without rounding drift", "[music]")
{
    const auto grid = BeatGrid::steady (0.35, 127.98);
    REQUIRE (grid.isValid());
    CHECK (grid.isSteady());
    CHECK (std::abs (grid.bpm() - 127.98) < 1.0e-9);

    for (const double beat : { -8.0, 0.0, 1.0, 64.0, 640.0, 1500.0 })
    {
        CHECK (std::abs (grid.secondsAt (beat) - (0.35 + beat * 60 / 127.98)) < 1.0e-9);
        CHECK (std::abs (grid.beatAt (grid.secondsAt (beat)) - beat) < 1.0e-9);
    }
}

TEST_CASE ("A grid with anchors follows a drummer and goes on past both ends", "[music]")
{
    const auto grid = BeatGrid::fromAnchors ({ { 0, 1 }, { 16, 9 }, { 32, 16.9 } });
    REQUIRE (grid.isValid());
    CHECK (grid.secondsAt (16) == 9);
    CHECK (grid.secondsAt (8) == 5);
    CHECK (std::abs (grid.secondsAt (-2) - 0) < 1.0e-12);
    CHECK (std::abs (grid.secondsAt (48) - 24.8) < 1.0e-9);
    CHECK (grid.bpmAt (3) == 120);
    CHECK (std::abs (grid.bpmAt (20) - 60 * 16 / 7.9) < 1.0e-9);
}

TEST_CASE ("The tempo of a grid is the one that most of the track has", "[music]")
{
    // A slow intro of 32 beats, then 200 beats that waver a little around 125.
    std::vector<BeatGrid::Anchor> anchors { { 0, 0 }, { 32, 32 * 60 / 90.0 } };
    for (int i = 1; i <= 10; ++i)
        anchors.push_back ({ 32 + i * 20.0, anchors.back().seconds + 20 * 60 / (i % 2 == 0 ? 125.2 : 124.8) });

    CHECK (std::abs (BeatGrid::fromAnchors (anchors).bpm() - 125) < 0.1);
}

TEST_CASE ("Anchors that don't rise make no grid", "[music]")
{
    CHECK_FALSE (BeatGrid::fromAnchors ({ { 0, 1 } }).isValid());
    CHECK_FALSE (BeatGrid::fromAnchors ({ { 0, 1 }, { 4, 1 } }).isValid());
    CHECK_FALSE (BeatGrid::fromAnchors ({ { 4, 1 }, { 4, 3 } }).isValid());
    CHECK_FALSE (BeatGrid::steady (0, 0).isValid());
    CHECK_FALSE (BeatGrid::steady (0, NAN).isValid());
    CHECK (BeatGrid().secondsAt (3) == 1.5);
}

TEST_CASE ("A grid can be shifted, have its bar moved and be read in half time", "[music]")
{
    const auto grid = BeatGrid::steady (1, 120);
    CHECK (std::abs (grid.shiftedBy (0.01).secondsAt (0) - 1.01) < 1.0e-12);
    CHECK (std::abs (grid.withDownbeatMoved (2).secondsAt (0) - 2) < 1.0e-12);
    CHECK (std::abs (grid.scaled (0.5).bpm() - 60) < 1.0e-9);
}

TEST_CASE ("Tempo maps are exact in both directions for ten hours", "[music]")
{
    std::mt19937 random (7);
    const auto number = [&random] (double low, double high) { return low + (high - low) * (double) random() / (double) std::mt19937::max(); };

    for (int round = 0; round < 20; ++round)
    {
        std::vector<TempoMap::Point> points;
        double beat = number (-50, 50);

        for (int i = 0; i < 60; ++i, beat += number (0.5, 2500))
            points.push_back ({ beat, number (60, 190), random() % 2 == 0 });

        const auto map = TempoMap::make (points, 44100, 12345);
        REQUIRE (map);

        double worst = 0, last = -1.0e300;
        for (int i = 0; i < 2000; ++i)
        {
            const double frame = number (-1.0e6, 10 * 3600 * 44100.0);
            worst = std::max (worst, std::abs (map->frameAt (map->beatAt (frame)) - frame));
        }
        CHECK (worst < 1.0e-4);

        for (double frame = 0; frame < 1.0e8; frame += 99991)
        {
            const double now = map->beatAt (frame);
            REQUIRE (now > last);
            last = now;
        }
    }
}

TEST_CASE ("A tempo glides evenly in time", "[music]")
{
    const std::vector<TempoMap::Point> points { { 0, 120, true }, { 64, 128, false } };
    const auto map = TempoMap::make (points, 48000);
    REQUIRE (map);

    const double end = map->frameAt (64);
    CHECK (std::abs (end - 64 * 60 / 124.0 * 48000) < 1.0e-6);         // the mean tempo
    CHECK (std::abs (map->bpmAt (end / 2) - 124) < 1.0e-9);
    CHECK (std::abs (map->bpmAt (end + 1) - 128) < 1.0e-9);
    CHECK (std::abs (map->bpmAt (-5000) - 120) < 1.0e-9);
}

TEST_CASE ("Impossible tempo maps are refused with a reason", "[music]")
{
    using Points = std::vector<TempoMap::Point>;
    CHECK_FALSE (TempoMap::make (Points {}, 44100));
    CHECK_FALSE (TempoMap::make (Points { { 0, 0 } }, 44100));
    CHECK_FALSE (TempoMap::make (Points { { 4, 120 }, { 4, 121 } }, 44100));
    CHECK_FALSE (TempoMap::make (Points { { 0, 120 } }, 0));
}
