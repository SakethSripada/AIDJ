#include "Allocations.h"
#include "ClickDetector.h"
#include "EngineTests.h"
#include "engine/deck/TapeReader.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz;
using namespace spritz::engine;
using namespace spritz::engine::test;

TEST_CASE ("the tape is read in one go, also before the track begins", "[engine][deck]")
{
    struct Straight : Course
    {
        double tapeAt (double ahead) const noexcept override    { return ahead; }
        Piece pieceAt (Frame) const noexcept override           { return {}; }
    } course;

    struct Counted : PcmAsset
    {
        mutable int reads = 0;
        Frame frames() const override                           { return 1000; }
        int stems() const override                              { return 1; }
        bool read (int, Frame start, std::span<float> left, std::span<float> right) const noexcept override
        {
            ++reads;
            for (std::size_t i = 0; i < left.size(); ++i) left[i] = right[i] = (float) (start + (Frame) i);
            return true;
        }
    } asset;

    std::array<float, 256> left, right;
    ChannelPointers out {};
    out[0] = left.data(); out[1] = right.data();

    for (const Frame start : { (Frame) -5000, (Frame) -100, (Frame) 0, (Frame) 700 })
    {
        TapeReader reader;
        asset.reads = 0;
        CHECK (reader.read (course, asset, start, 256, out));
        CHECK (asset.reads == 1);
        CHECK (left[0] == (float) start);
        CHECK (right[255] == (float) (start + 255));
    }
}

TEST_CASE ("At its own tempo a record comes out bit for bit", "[engine]")
{
    const auto music = musicAt (120, 400000);
    Stage stage;
    stage.player.publish (planOf ({ { .asset = music, .startBeat = 1, .endBeat = 16 } }));
    stage.run (300032);

    std::vector<float> l (300032), r (300032);
    music->read (0, -22050, l, r);

    const auto& heard = stage.left (0);
    CHECK (std::all_of (heard.begin(), heard.begin() + 22050 - 88, [] (float x) { return x == 0; }));
    int different = 0;
    for (std::size_t i = 22050; i < heard.size(); ++i) different += heard[i] != l[i] ? 1 : 0;
    CHECK (different == 0);
}

TEST_CASE ("Starting in the middle of a record is the same as having played up to there", "[engine]")
{
    const auto plan = planOf ({ { .asset = musicAt (120, 900000), .trackBpm = 120 } }, { { 0, 121.7, true }, { 64, 131, false } });
    Stage whole, part;
    whole.player.publish (plan);
    whole.run (6400 * 64);
    part.player.publish (plan);
    part.player.seek (4000 * 64);
    part.run (2400 * 64);

    int different = 0;
    for (std::size_t i = 256; i < part.left (0).size(); ++i) different += part.left (0)[i] != whole.left (0)[4000 * 64 + i] ? 1 : 0;
    CHECK (different == 0);
}

TEST_CASE ("A loop with a length between two frames stays in time for ten thousand rounds", "[engine]")
{
    // A quarter of a beat at 120.37 BPM.
    const double beat = 60 * rate / 120.37, length = beat / 4;
    PlannedTrack track { .asset = clicksAt (4 * beat + 300, length, 400000), .trackBpm = 120.37, .endBeat = 2600 };
    track.tape = { { 0, 4 * beat, length, 10000 } };

    Stage stage;
    stage.player.publish (planOf ({ track }, { { 0, 120.37, false } }));
    stage.run ((Frame) (10000 * length) / 64 * 64);

    const auto clicks = clicksIn (stage.left (0));
    REQUIRE (clicks.size() > 9990);
    double worst = 0;
    for (std::size_t i = 0; i < clicks.size(); ++i) worst = std::max (worst, std::abs (clicks[i] - (300 + (double) i * length)));
    CHECK (worst < 1.0);
}

TEST_CASE ("Seams of the tape don't click, and what comes after them is whole", "[engine]")
{
    const auto tone = sineAt (997, 0.5, 600000);
    PlannedTrack track { .asset = tone, .endBeat = 16 };
    track.tape = { { 0, 0, 20000.3, 1 }, { 20000.3, 100123.7, 7001.25, 5 }, { 20000.3 + 5 * 7001.25, 300000, 400000, 1 } };

    Stage stage;
    stage.player.publish (planOf ({ track }));
    stage.run (64 * 2000);
    CHECK (loudestClick (stage.left (0), 2000, 126000).level < -75);

    // The same without a fade, so that the detector is known to find it.
    for (auto& span : track.tape) span.fadeFrames = 0;
    Stage broken;
    broken.player.publish (planOf ({ track }));
    broken.run (64 * 2000);
    CHECK (loudestClick (broken.left (0), 2000, 126000).level > -50);

    // A click right on the landing point keeps its height.
    PlannedTrack jump { .asset = clicksAt (100024, 50000, 400000), .endBeat = 16 };
    jump.tape = { { 0, 1000, 10000, 1 }, { 10000, 100000, 200000, 1 } };
    Stage landing;
    landing.player.publish (planOf ({ jump }));
    landing.run (64 * 300);
    CHECK (landing.left (0)[10024] == Catch::Approx (0.8).margin (0.001));
}

TEST_CASE ("A fade between equal sounds keeps the level, and so does one between different ones", "[engine]")
{
    // A whole number of periods apart, so both sides are the same.
    PlannedTrack same { .asset = sineAt (441, 0.5, 400000), .endBeat = 16 };
    same.tape = { { 0, 0, 20000, 1 }, { 20000, 120000, 200000, 1 } };
    Stage stage;
    stage.player.publish (planOf ({ same }));
    stage.run (64 * 500);
    CHECK (levelOf (stage.left (0), 19780, 20000) == Catch::Approx (levelOf (stage.left (0), 10000, 14410)).margin (0.1));

    std::uint32_t n = 1;
    PlannedTrack noise { .asset = soundOf (400000, [&n] (Frame) { n = n * 1664525u + 1013904223u; return (double) n / 4294967296.0 - 0.5; }), .endBeat = 16 };
    noise.tape = same.tape;
    noise.tape[0].fadeFrames = 1000;
    Stage different;
    different.player.publish (planOf ({ noise }));
    different.run (64 * 500);
    CHECK (levelOf (different.left (0), 19400, 19600) == Catch::Approx (-10.8).margin (1.0));
}

TEST_CASE ("Records on several decks stay together through every change of tempo", "[engine]")
{
    // 60 minutes in one glide and a few steps. Clicks sit on the beats of both tracks.
    const std::vector<TempoMap::Point> tempo { { 0, 118, true }, { 6000, 136, false }, { 6400, 128, false }, { 7000, 131, true }, { 7600, 125, false } };
    const auto a = clicksAt (0, 60 * rate / 124, (Frame) (3700 * rate)), b = clicksAt (0, 60 * rate / 131.5, (Frame) (3700 * rate));
    const auto plan = planOf ({ { .deck = 0, .asset = a, .trackBpm = 124, .endBeat = 7680, .id = 1 },
                                { .deck = 1, .asset = b, .trackBpm = 131.5, .endBeat = 7680, .id = 2 } }, tempo);

    double worst = 0;

    for (const double beat : { 1000.0, 3000.0, 5990.0, 6390.0, 6990.0, 7590.0 })
    {
        Stage stage;
        const Frame start = (Frame) plan->tempo.frameAt (beat) / 64 * 64;
        stage.player.publish (plan);
        stage.player.seek (start);
        stage.run (64 * 7000);

        for (const int deck : { 0, 1 })
        {
            const auto clicks = clicksIn (stage.left (deck), 1000);
            REQUIRE (clicks.size() > 15);
            for (const double click : clicks)
            {
                const double at = plan->tempo.beatAt (click + (double) start);
                worst = std::max (worst, std::abs (plan->tempo.frameAt (std::round (at)) - click - (double) start));
            }
        }
    }

    CHECK (worst < 0.5);
}

TEST_CASE ("A turntable passes through a standstill and plays backward without a click", "[engine]")
{
    const auto tone = sineAt (600, 0.5, 400000);
    Stage stage;
    stage.player.load (0, { tone, BeatGrid::steady (0, 120), 1, 1 });
    stage.send (SetKeyLock { 0, false });
    stage.send (Jump { 0, 4, 0, 0 });
    stage.run (640);

    // Rates from 4 to -4 and back, in small steps like those of a controller.
    for (int i = 0; i <= 400; ++i)
    {
        stage.send (Scratch { 0, (float) (4 * std::cos (i * 2 * std::numbers::pi / 200)) });
        stage.run (256);
    }

    CHECK (loudestClick (stage.left (0), 700, stage.left (0).size()).level < -62);
}

TEST_CASE ("Twice the speed doesn't fold the treble back", "[engine]")
{
    for (const double hertz : { 14000.0, 18000.0 })
    {
        Stage stage;
        stage.player.load (0, { sineAt (hertz, 0.5, 400000), {}, 1, 1 });
        stage.send (SetKeyLock { 0, false });
        stage.send (SetRate { 0, 2 });
        stage.send (Play { 0 });
        stage.run (64 * 400);
        CHECK (levelOf (stage.left (0), 8000, 25000) < -80);
    }
}

TEST_CASE ("The turntable is transparent at small changes of tempo", "[engine]")
{
    Stage stage;
    stage.player.load (0, { sineAt (5000, 0.5, 400000), {}, 1, 1 });
    stage.send (SetKeyLock { 0, false });
    stage.send (SetRate { 0, 1.04 });
    stage.send (Play { 0 });
    stage.run (64 * 1000);

    // What is left when the expected tone is taken away.
    const auto& x = stage.left (0);
    double s = 0, c = 0;
    const double w = 2 * std::numbers::pi * 5200 / rate;
    for (std::size_t i = 10000; i < 54100; ++i) { s += x[i] * std::sin (w * (double) i); c += x[i] * std::cos (w * (double) i); }
    s *= 2.0 / 44100;
    c *= 2.0 / 44100;
    double rest = 0;
    for (std::size_t i = 10000; i < 54100; ++i) rest += std::pow (x[i] - s * std::sin (w * (double) i) - c * std::cos (w * (double) i), 2);

    CHECK (std::hypot (s, c) == Catch::Approx (0.5).epsilon (0.001));
    CHECK (10 * std::log10 (rest / 44100) < -85);
}
