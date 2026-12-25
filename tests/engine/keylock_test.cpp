#include "Allocations.h"
#include "ClickDetector.h"
#include "EngineTests.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz;
using namespace spritz::engine;
using namespace spritz::engine::test;

namespace
{
/** How much of a sound is one tone, as a level. */
double toneIn (const std::vector<float>& x, double hertz, std::size_t from, std::size_t to)
{
    double s = 0, c = 0;
    const double w = 2 * std::numbers::pi * hertz / rate;
    for (std::size_t i = from; i < to; ++i)
    {
        s += x[i] * std::sin (w * (double) i);
        c += x[i] * std::cos (w * (double) i);
    }
    return 2 * std::hypot (s, c) / (double) (to - from);
}

double worstError (const std::vector<double>& clicks, const TempoMap& tempo, double start)
{
    double worst = 0;
    for (const double click : clicks)
        worst = std::max (worst, std::abs (tempo.frameAt (std::round (tempo.beatAt (click + start))) - click - start));
    return worst;
}
}

TEST_CASE ("With key lock the tempo changes and the pitch doesn't", "[engine]")
{
    for (const bool lock : { true, false })
    {
        Stage stage;
        stage.player.publish (planOf ({ { .asset = sineAt (440, 0.5, 700000), .trackBpm = 120, .pitch = lock ? Pitch::keyLocked : Pitch::vinyl } },
                                      { { 0, 127.2, false } }));
        stage.run (64 * 3000);
        CHECK (toneIn (stage.left (0), lock ? 440 : 466.4, 20000, 64100) == Catch::Approx (0.5).epsilon (0.03));
    }
}

TEST_CASE ("A stretched record starts on its beat, at full level, and never drifts", "[engine]")
{
    const std::vector<TempoMap::Point> tempo { { 0, 118, true }, { 7000, 136, false } };
    const auto map = *TempoMap::make (tempo, rate);

    // Played from the start.
    {
        Stage stage;
        stage.player.publish (planOf ({ { .asset = clicksAt (4 * 60 * rate / 124, 60 * rate / 124, 700000), .trackBpm = 124, .startBeat = 8, .endBeat = 24, .trackBeat = 4,
                                          .pitch = Pitch::keyLocked } }, tempo));
        stage.run (64 * 7000);
        const auto clicks = clicksIn (stage.left (0));
        REQUIRE (clicks.size() >= 11);
        CHECK (std::abs (clicks.front() - map.frameAt (8)) < 22);
        CHECK (std::abs (stage.left (0)[(std::size_t) std::llround (clicks.front())]) > 0.7);
        CHECK (worstError (clicks, map, 0) < 22);                       // half a millisecond
    }

    // And an hour later.
    {
        const auto plan = planOf ({ { .asset = clicksAt (0, 60 * rate / 124, (Frame) (3700 * rate)), .trackBpm = 124, .endBeat = 7400, .pitch = Pitch::keyLocked } }, tempo);
        for (const double beat : { 100.0, 3500.0, 6950.0, 7300.0 })
        {
            const Frame start = (Frame) map.frameAt (beat) / 64 * 64;
            Stage stage;
            stage.player.publish (plan);
            stage.player.seek (start);
            stage.run (64 * 3000);
            CHECK (worstError (clicksIn (stage.left (0), 500), map, (double) start) < 22);
        }
    }
}

TEST_CASE ("Position-driven stretching doesn't drift while it runs", "[engine]")
{
    // Ten minutes without a new start, the tempo moving all the time.
    const std::vector<TempoMap::Point> tempo { { 0, 118, true }, { 640, 136, true }, { 1270, 121, false } };
    const auto map = *TempoMap::make (tempo, rate);
    Stage stage;
    stage.player.publish (planOf ({ { .asset = clicksAt (0, 60 * rate / 124, (Frame) (640 * rate)), .trackBpm = 124, .endBeat = 1270, .pitch = Pitch::keyLocked } }, tempo));
    stage.run ((Frame) (595 * rate) / 64 * 64);

    const auto clicks = clicksIn (stage.left (0));
    REQUIRE (clicks.size() > 1200);
    CHECK (worstError (clicks, map, 0) < 22);

    const std::vector<double> last (clicks.end() - 60, clicks.end());
    CHECK (worstError (last, map, 0) < 22);
}

TEST_CASE ("Stems that are stretched together add up to the stretched track", "[engine]")
{
    const std::vector<TempoMap::Point> tempo { { 0, 124, false } };
    std::array<double, 2> levels {};

    for (const int stems : { 1, 4 })
    {
        Stage stage;
        stage.player.publish (planOf ({ { .asset = musicAt (120, 600000, stems), .pitch = Pitch::keyLocked } }, tempo));
        stage.run (64 * 6000);
        levels[stems == 1 ? 0 : 1] = levelOf (stage.left (0), 50000, 380000);
    }

    CHECK (std::abs (levels[0] - levels[1]) < 0.15);
}

TEST_CASE ("The pitch follows the key shift, with and without key lock", "[engine]")
{
    for (const bool lock : { true, false })
    {
        Stage stage;
        auto plan = planOf ({ { .asset = sineAt (440, 0.5, 700000), .pitch = lock ? Pitch::keyLocked : Pitch::vinyl } }, { { 0, 127.2, false } });
        plan->lanes.push_back ({ deckParam (0, DeckParam::semitones), { { 0, 2 } } });
        stage.player.publish (plan);
        stage.run (64 * 3000);
        const double expected = 440 * std::exp2 (2 / 12.0) * (lock ? 1 : 1.06);

        double loudest = 0, found = 0;
        for (double hertz = expected - 20; hertz < expected + 20; hertz += 0.25)
        {
            const double level = toneIn (stage.left (0), hertz, 20000, 64100);
            if (level > loudest) { loudest = level; found = hertz; }
        }

        // The stretcher places a shifted partial to a fraction of its bins, which is a few cents.
        CHECK (std::abs (1200 * std::log2 (found / expected)) < 6);
        CHECK (levelOf (stage.left (0), 20000, 64100) == Catch::Approx (-9.03).margin (0.5));
    }
}

TEST_CASE ("Switching key lock while playing is a short fade without a gap", "[engine]")
{
    Stage stage;
    stage.player.load (0, { sineAt (440, 0.5, 700000), {}, 1, 1 });
    stage.send (SetRate { 0, 1.03 });
    stage.send (Play { 0 });
    stage.run (64 * 400);

    for (const bool on : { false, true, false, true })
    {
        stage.send (SetKeyLock { 0, on });
        stage.run (64 * 200);
        CHECK (toneIn (stage.left (0), on ? 440 : 453.2, stage.left (0).size() - 6400, stage.left (0).size()) > 0.47);
    }

    const auto& x = stage.left (0);
    CHECK (loudestClick (x, 1000, x.size()).level < -70);
    for (std::size_t i = 2000; i + 441 < x.size(); i += 441) REQUIRE (levelOf (x, i, i + 441) > -13);
}

TEST_CASE ("Nothing allocates while a deck is played", "[engine]")
{
    const auto one = musicAt (120, 900000), four = musicAt (126, 900000, 4);
    auto plan = planOf ({ { .deck = 0, .asset = one, .startBeat = 1, .endBeat = 40, .pitch = Pitch::keyLocked, .id = 1 },
                          { .deck = 1, .asset = four, .trackBpm = 126, .startBeat = 4, .endBeat = 40, .pitch = Pitch::keyLocked, .id = 2 } }, { { 0, 124, true }, { 32, 127, false } });
    plan->lanes.push_back ({ deckParam (0, DeckParam::fader), { { 0, 1, LanePoint::Curve::linear }, { 100000, 0 } } });
    auto next = std::make_shared<CompiledPlan> (*plan);
    next->revision = 2;
    next->validFrom = 64 * 1200;

    Player player { Config {} };
    auto sounds = std::make_unique<std::array<DeckSound, maxDecks>>();
    ParamBlock params;
    MixerTime when;
    player.publish (plan);

    const auto render = [&] (int quanta)
    {
        return spritz::test::allocationsIn ([&]
        {
            for (int i = 0; i < quanta; ++i)
            {
                player.receive (nullptr);
                player.render (*sounds, params, when, nullptr);
            }
        });
    };

    CHECK (render (800) == 0);
    player.publish (next);
    CHECK (render (600) == 0);

    player.load (2, { four, BeatGrid::steady (0, 126), 3, 1 });
    std::uint32_t random = 5;

    for (int i = 0; i < 300; ++i)
    {
        random = random * 1664525u + 1013904223u;
        const auto deck = (std::uint8_t) ((random >> 8) % 3);
        const float amount = (float) ((random >> 12) % 1000) / 1000.0f;
        const std::array<Command::What, 14> all { TakeDeck { deck }, Play { deck }, Stop { deck, amount > 0.7f ? 0.2f : 0.0f }, Jump { deck, amount * 30, 1, amount * 20 },
            SetLoop { deck, std::floor (amount * 16), 4 * amount, true }, SetLoop { deck, 0, 0, false }, SetSync { deck, true, amount > 0.5f, 1 }, Scratch { deck, amount * 4 - 2 },
            EndScratch { deck }, SetSlip { deck, amount > 0.5f }, SetTempo { 120 + 10 * (double) amount, 0.1f }, SetKeyLock { deck, amount > 0.3f }, ReturnDeck { deck, amount }, ReleaseTempo {} };
        player.send ({ all[(random >> 24) % all.size()] });
        if (i % 40 == 0) player.replaceAsset (3, i % 80 == 0 ? one : four);
        REQUIRE (render (20) == 0);
        for (Event e; player.nextEvent (e);) {}
    }
}
