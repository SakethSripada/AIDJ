#include "Allocations.h"
#include "ClickDetector.h"
#include "RandomPlan.h"
#include "engine/deck/Motion.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

/** The engine with its real mixer, in situations that a long night brings. */
using namespace spritz;
using namespace spritz::engine;
using namespace spritz::engine::test;
using Catch::Approx;

namespace
{
double toneIn (const std::vector<float>& x, double hertz, std::size_t from, std::size_t to)
{
    double s = 0, c = 0;
    for (std::size_t i = from; i < to; ++i)
    {
        const double t = 2 * std::numbers::pi * hertz * (double) i / rate;
        s += (double) x[i] * std::sin (t);
        c += (double) x[i] * std::cos (t);
    }
    return 2 * std::hypot (s, c) / (double) (to - from);
}

/** Tones for the stems, each with a frequency of its own. */
AssetRef tones (std::array<double, numStems> hertz, double level, Frame frames)
{
    std::array<std::vector<float>, numStems> x;
    std::vector<RamPcm::Stereo> stems;
    for (std::size_t s = 0; s < x.size(); ++s)
    {
        for (Frame i = 0; i < frames; ++i) x[s].push_back ((float) (level * std::sin (2 * std::numbers::pi * hertz[s] * (double) i / rate)));
        stems.push_back ({ x[s], x[s] });
    }
    return *RamPcm::make (stems);
}

/** A sound of which a part can be taken out of memory. */
class Holey final : public PcmAsset
{
public:
    Holey (AssetRef whole) : asset (std::move (whole)) {}

    Frame frames() const override                       { return asset->frames(); }
    int stems() const override                          { return asset->stems(); }

    bool read (int stem, Frame start, std::span<float> left, std::span<float> right) const noexcept override
    {
        if (start < holeEnd && start + (Frame) left.size() > holeStart)
        {
            std::fill (left.begin(), left.end(), 0.0f);
            std::fill (right.begin(), right.end(), 0.0f);
            return false;
        }
        return asset->read (stem, start, left, right);
    }

    Frame holeStart = 0, holeEnd = 0;

private:
    AssetRef asset;
};
}

TEST_CASE ("Eight decks of stems play at once, jump at once, and allocate nothing", "[engine][whole]")
{
    constexpr std::array low { 300.0, 350.0, 400.0, 470.0, 550.0, 640.0, 740.0, 860.0 };
    std::vector<PlannedTrack> tracks;
    for (int d = 0; d < maxDecks; ++d)
    {
        const double hertz = low[(std::size_t) d];
        tracks.push_back ({ .deck = d, .asset = tones ({ hertz, hertz * 4, hertz * 4.1, hertz * 4.2 }, 0.02, 1200000), .trackBpm = 120.0 + d, .endBeat = 60,
                            .pitch = Pitch::keyLocked, .id = (std::uint64_t) d + 1 });
    }

    Device device;
    device.engine.publish (planOf (std::move (tracks), { { 0, 124, false } }));
    device.heard.reserve (64 * 6000);

    const auto isWhole = [&]
    {
        const auto end = device.heard.size(), start = end - 22050;
        for (const double hertz : low) CHECK (toneIn (device.heard, hertz, start, end) == Approx (0.02).epsilon (0.12));
    };

    const auto allocations = spritz::test::allocationsIn ([&] { device.run (1500); });
    CHECK (allocations == 0);
    isWhole();

    for (std::uint8_t d = 0; d < maxDecks; ++d) device.engine.send ({ TakeDeck { d } });
    device.run (400);

    // Every deck needs a second stretcher now, and there are fewer than that.
    for (std::uint8_t d = 0; d < maxDecks; ++d) device.engine.send ({ Jump { d, 32, 1, device.engine.snapshot().decks[d].beat } });
    CHECK (spritz::test::allocationsIn ([&] { device.run (1200); }) == 0);
    isWhole();

    const auto s = device.engine.snapshot();
    for (const auto& deck : s.decks)
    {
        CHECK (deck.isPlaying);
        CHECK (deck.locksPhase);
        CHECK (std::abs (deck.beat - s.beat - std::round (deck.beat - s.beat)) < 1.0e-6);
    }
}

TEST_CASE ("Stems that become ready under a playing deck obey their faders at once", "[engine][whole]")
{
    const std::array hertz { 330.0, 440.0, 660.0, 880.0 };
    const auto four = tones (hertz, 0.1, 1500000);
    const auto one = soundOf (1500000, [&] (Frame i)
    {
        double sum = 0;
        for (const double h : hertz) sum += 0.1 * std::sin (2 * std::numbers::pi * h * (double) i / rate);
        return sum;
    });

    for (const auto pitch : { Pitch::vinyl, Pitch::keyLocked })
    {
        auto plan = planOf ({ { .asset = one, .endBeat = 60, .pitch = pitch, .id = 7 } });
        plan->lanes.push_back ({ stemGain (0, Stem::vocals), { { 0, 0 } } });

        Device device;
        device.engine.publish (plan);
        device.run (1000);
        CHECK (toneIn (device.heard, 880, 30000, 63000) == Approx (0.1).epsilon (0.05));     // nothing to take away yet

        device.engine.replaceAsset (7, four);
        device.run (1200);
        const auto end = device.heard.size();
        CHECK (toneIn (device.heard, 880, end - 44100, end) < 0.001);
        for (const double h : { 330.0, 440.0, 660.0 }) CHECK (toneIn (device.heard, h, end - 44100, end) == Approx (0.1).epsilon (0.05));
        CHECK (loudestClick (device.heard, 2000, end).level < -75);
    }
}

TEST_CASE ("A gap in memory is met with a fade, told once, and left in time", "[engine][whole]")
{
    for (const auto pitch : { Pitch::vinyl, Pitch::keyLocked })
    {
        auto asset = std::make_shared<Holey> (sineAt (300, 0.4, 1500000));
        asset->holeStart = 100000;
        asset->holeEnd = 140000;
        Device device;
        device.engine.publish (planOf ({ { .asset = asset, .endBeat = 60, .pitch = pitch } }));
        device.run (2000);
        CHECK (device.engine.snapshot().decks[0].isStarved);
        CHECK (levelOf (device.heard, 110000, 128000) < -60);
        CHECK (levelOf (device.heard, 50000, 94000) == Approx (-10.97).margin (0.3));

        device.run (1000);
        const auto s = device.engine.snapshot();
        CHECK_FALSE (s.decks[0].isStarved);
        CHECK (s.decks[0].sourceSeconds == Approx (64 * 3000 / rate).margin (1.0e-6));
        CHECK (levelOf (device.heard, 150000, 190000) == Approx (-10.97).margin (0.3));
        CHECK (loudestClick (device.heard, 500, device.heard.size()).level < -60);

        int told = 0;
        for (const auto& e : device.takeEvents()) told += e.kind == Event::Kind::starved ? 1 : 0;
        CHECK (told == 1);
    }
}

TEST_CASE ("When nobody plans any more, the music still goes on", "[engine][whole]")
{
    auto plan = planOf ({ { .deck = 0, .asset = musicAt (124, 1500000, 4), .trackBpm = 124, .endBeat = 40, .pitch = Pitch::keyLocked, .id = 1 },
                          { .deck = 1, .asset = musicAt (127, 1500000), .trackBpm = 127, .startBeat = 20, .endBeat = 40, .pitch = Pitch::keyLocked, .id = 2 } }, { { 0, 126, false } });
    plan->plannedUntil = (Frame) plan->tempo.frameAt (40);
    Device device;
    device.engine.publish (plan);
    device.run ((int) (80 * rate / 64));

    CHECK (device.engine.snapshot().beat > 160);
    for (std::size_t i = 4410; i + 88200 < device.heard.size(); i += 44100) CHECK (levelOf (device.heard, i, i + 88200) > -28);

    int ended = 0;
    for (const auto& e : device.takeEvents()) ended += e.kind == Event::Kind::planEnded ? 1 : 0;
    CHECK (ended == 1);
}

TEST_CASE ("A plan that was refused works when it is made for later", "[engine][whole]")
{
    const auto music = musicAt (120, 1500000);
    const auto plan = planOf ({ { .asset = music, .endBeat = 60 } });
    Device device;
    device.engine.publish (plan);
    device.run (1000);

    auto next = std::make_shared<CompiledPlan> (*plan);
    next->revision = 2;
    next->validFrom = device.engine.position() + 640;
    next->lanes.push_back ({ deckParam (0, DeckParam::fader), { { 0, 1 }, { next->validFrom, 0 } } });
    device.engine.publish (next);
    device.run (100);

    next = std::make_shared<CompiledPlan> (*next);
    next->revision = 3;
    next->validFrom = device.engine.position() + device.engine.guard();
    next->lanes.back().points[1].at = next->validFrom;
    const auto silentFrom = (std::size_t) next->validFrom;
    device.engine.publish (next);
    device.run (1000);

    std::vector<std::pair<Event::Kind, std::uint64_t>> plans;
    for (const auto& e : device.takeEvents())
        if (e.kind == Event::Kind::planAdopted || e.kind == Event::Kind::planTooLate) plans.push_back ({ e.kind, e.a });
    CHECK ((plans == std::vector<std::pair<Event::Kind, std::uint64_t>> { { Event::Kind::planAdopted, 0 }, { Event::Kind::planTooLate, 2 }, { Event::Kind::planAdopted, 3 } }));
    CHECK (levelOf (device.heard, silentFrom - 20000, silentFrom) > -30);
    CHECK (levelOf (device.heard, silentFrom + 1000, silentFrom + 20000) < -90);
}

TEST_CASE ("Random sets with random hands never break anything", "[engine][whole]")
{
    for (std::uint32_t seed = 41; seed <= 45; ++seed)
    {
        CAPTURE (seed);
        Dice dice (seed);
        const RandomPlan kind { .decks = 1 + dice.below (maxDecks), .beats = 64 };
        const auto plan = kind.make (seed);
        Device device;
        device.engine.publish (plan);
        device.engine.loadSample (0, sineAt (1000, 0.1, 30000), 1);
        device.heard.reserve (64 * 20000);
        std::uint64_t revision = 1;

        for (int i = 0; i < 250; ++i)
        {
            device.engine.send ({ randomTouch (dice, kind.decks) });
            if (dice.oneIn (20)) device.engine.send ({ PlaySample { 0, 1, dice.oneIn (3), dice.oneIn (2) } });
            if (dice.oneIn (20)) device.engine.send ({ StopSample { 0 } });
            if (dice.oneIn (30)) device.engine.send ({ Pause { true } });
            if (dice.oneIn (3)) device.engine.send ({ Pause { false } });

            if (dice.oneIn (10))
            {
                auto next = std::make_shared<CompiledPlan> (*plan);
                next->revision = ++revision;
                next->validFrom = device.engine.position() + device.engine.guard() * dice.below (3);
                device.engine.publish (std::move (next));
            }

            REQUIRE (spritz::test::allocationsIn ([&] { device.run (dice.below (60)); }) == 0);
            for (const auto& e : device.takeEvents()) REQUIRE (e.kind != Event::Kind::badSamples);

            const auto s = device.engine.snapshot();
            REQUIRE (std::isfinite (s.beat + s.bpm));
            for (const auto& deck : s.decks) REQUIRE (std::isfinite (deck.beat + deck.rate + deck.sourceSeconds + deck.slipBeat));
        }

        const auto [low, high] = std::minmax_element (device.heard.begin(), device.heard.end());
        CHECK (*low >= -1);
        CHECK (*high <= 1);
        CHECK (std::none_of (device.heard.begin(), device.heard.end(), [] (float x) { return std::isnan (x); }));
    }
}

TEST_CASE ("Hands that follow the set are still on the beat after ten hours", "[engine][whole]")
{
    // Only the motion, since the sound comes from wherever that is.
    const PlanView noPlan;
    SetTime time (noPlan, rate);
    const auto steady = BeatGrid::steady (0.123, 126.37), slow = BeatGrid::steady (0.05, 87.02);
    std::array<Motion, 3> decks { Motion (time, steady, rate, 1 << 30), Motion (time, slow, rate, 1 << 30), Motion (time, steady, rate, 1 << 30) };

    for (auto& d : decks)
    {
        d.setSync (true, true, 1);
        d.play();
    }

    Dice dice (5);
    double nudged = 0;

    for (std::int64_t q = 0; q < (std::int64_t) (36000 * rate / quantum); ++q)
    {
        if (q % 20000 == 0)
        {
            time.setTempo (dice.between (118, 132), dice.between (0, 8));
            const double by = dice.between (-0.01, 0.01);
            nudged += by;
            decks[1].nudge (by);
            decks[2].setLoop (true, 8 * std::floor (decks[2].beat() / 8), dice.oneIn (2) ? 1 : 4);
        }

        time.advance();
        for (auto& d : decks)
        {
            d.advance();
            if (d.beat() > 1000) d.jump (d.beat() - 960, 0, 0);
        }
    }

    const auto isInPhase = [&] (double beats) { return std::abs (beats - std::round (beats)) < 1.0e-6; };
    CHECK (time.beatAhead (0) > 36000 * 118 / 60.0);
    CHECK (isInPhase (decks[0].beat() - time.beatAhead (0)));
    CHECK (isInPhase (decks[1].beat() - time.beatAhead (0) - nudged));
    CHECK (isInPhase (decks[2].beat() - time.beatAhead (0)));
    for (const auto& d : decks) CHECK (d.locksPhase());
}
