#include "ClickDetector.h"
#include "EngineTests.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <limits>

using namespace spritz;
using namespace spritz::engine;
using namespace spritz::engine::test;
using Catch::Approx;

namespace
{
std::shared_ptr<CompiledPlan> revised (const CompiledPlan& plan, std::uint64_t revision, Frame validFrom)
{
    auto next = std::make_shared<CompiledPlan> (plan);
    next->revision = revision;
    next->validFrom = validFrom;
    return next;
}

std::size_t firstDifference (const std::vector<float>& a, const std::vector<float>& b)
{
    return (std::size_t) (std::mismatch (a.begin(), a.end(), b.begin(), b.end()).first - a.begin());
}
}

TEST_CASE ("An edit of the future changes nothing before the frame from which it counts", "[engine][plan]")
{
    for (const auto pitch : { Pitch::vinyl, Pitch::keyLocked })
    {
        const auto music = musicAt (124, 900000);
        const auto plan = planOf ({ { .asset = music, .trackBpm = 124, .pitch = pitch } });
        const Frame from = 64 * 2500;

        auto next = revised (*plan, 2, from);
        next->decks[0][0].end = from;
        auto other = planOf ({ { .asset = sineAt (300, 0.3, 900000), .trackBpm = 124, .startBeat = from / (rate / 2), .pitch = pitch, .id = 2 } });
        next->decks[0].push_back (other->decks[0][0]);

        Stage before, after;
        before.player.publish (plan);
        after.player.publish (plan);
        before.run (64 * 4000);
        after.run (64 * 1500);
        after.player.publish (next);
        after.run (64 * 2500);

        CHECK (firstDifference (before.left (0), after.left (0)) >= (std::size_t) from);
        CHECK (after.state (0).track == 2);
        CHECK (after.count (Event::Kind::planAdopted) == 2);
        CHECK (loudestClick (after.left (0), (std::size_t) from - 500, (std::size_t) from + 500).level < -45);
    }
}

TEST_CASE ("A plan that changes nothing that is heard is not heard", "[engine][plan]")
{
    const auto plan = planOf ({ { .asset = musicAt (124, 900000), .trackBpm = 124, .pitch = Pitch::keyLocked } });
    Stage one, many;
    one.player.publish (plan);
    many.player.publish (plan);
    one.run (64 * 3000);

    for (int i = 0; i < 10; ++i)
    {
        many.run (64 * 300);
        many.player.publish (revised (*plan, (std::uint64_t) i + 2, many.player.position() + many.player.guard()));
    }

    CHECK (firstDifference (one.left (0), many.left (0)) == one.left (0).size());
}

TEST_CASE ("A plan that comes too late is refused, and the one before goes on", "[engine][plan]")
{
    const auto plan = planOf ({ { .asset = musicAt (120, 900000) } });
    Stage stage;
    stage.player.publish (plan);
    stage.run (64 * 1000);
    stage.takeEvents();

    auto late = revised (*plan, 7, stage.player.position() + 64);
    late->decks[0].clear();
    stage.player.publish (late);
    stage.run (64 * 1000);

    const auto events = stage.takeEvents();
    REQUIRE (events.size() == 1);
    CHECK (events[0].kind == Event::Kind::planTooLate);
    CHECK (events[0].a == 7);
    CHECK (levelOf (stage.left (0), 64 * 1500, 64 * 2000) > -40);
}

TEST_CASE ("Behind the end of what is planned the music goes on in a loop", "[engine][plan]")
{
    auto plan = planOf ({ { .asset = clicksAt (0, rate / 2, 2000000), .endBeat = 40 } });
    plan->plannedUntil = (Frame) (16 * rate / 2);
    Stage stage;
    stage.player.publish (plan);
    stage.run ((Frame) (40 * rate) / 64 * 64);

    CHECK (stage.count (Event::Kind::planEnded) == 1);
    const auto clicks = clicksIn (stage.left (0), 100);
    REQUIRE (clicks.size() >= 78);
    for (const double at : clicks) REQUIRE (std::abs (at / (rate / 2) - std::round (at / (rate / 2))) * rate / 2 < 1);
    CHECK (stage.state (0).sourceSeconds < 8.01);

    // A plan that comes then takes over from the loop.
    auto next = planOf ({ { .deck = 1, .asset = clicksAt (0, rate / 2, 2000000), .startBeat = 84, .endBeat = 100, .id = 2 } });
    next->revision = 2;
    next->validFrom = (Frame) (84 * rate / 2);
    stage.player.publish (next);
    stage.run ((Frame) (5 * rate) / 64 * 64);
    CHECK (stage.state (1).isPlaying);
    CHECK_FALSE (stage.state (0).isPlaying);
}

TEST_CASE ("Lanes move parameters along their curves", "[engine][plan]")
{
    using Curve = LanePoint::Curve;
    auto plan = planOf ({});
    const auto fader = deckParam (0, DeckParam::fader), drums = deckParam (1, DeckParam::drums);
    plan->lanes.push_back ({ fader, { { 6400, 0.2f, Curve::hold }, { 12800, 0, Curve::linear }, { 19200, 1, Curve::smooth }, { 25600, 0, Curve::hold } } });
    plan->lanes.push_back ({ drums, { { 0, 0, Curve::equalPowerIn }, { 6400, 1, Curve::equalPowerOut }, { 12800, 0, Curve::linear } } });

    Stage stage;
    stage.player.publish (plan);
    const auto at = [&] (Frame frame, ParamId id)
    {
        stage.runTo (frame + 64);
        return stage.params.decks[id.scope][id.index].start;
    };

    CHECK (at (3200, drums) == Approx (std::sqrt (0.5)).margin (0.001));
    CHECK (at (6464, fader) == Approx (0.2));
    CHECK (at (9600, drums) == Approx (std::sqrt (0.5)).margin (0.001));
    CHECK (at (16000, fader) == Approx (0.5).margin (0.001));
    CHECK (at (22400, fader) == Approx (0.5).margin (0.001));
    CHECK (at (30016, fader) == Approx (0));
}

TEST_CASE ("What a hand holds stays until it lets go, and then glides back", "[engine][plan]")
{
    auto plan = planOf ({});
    const auto fader = deckParam (0, DeckParam::fader);
    const auto ramp = [&] (const Stage& s) { return s.params.decks[0][fader.index]; };
    plan->lanes.push_back ({ fader, { { 0, 0.5f } } });

    Stage stage;
    stage.player.publish (plan);
    stage.run (640);
    stage.send (SetParam { fader, 1, 0.1f });

    // Never a step between one quantum and the next.
    float last = 0.5f, largest = 0;
    const auto follow = [&] (int quanta)
    {
        for (int i = 0; i < quanta; ++i)
        {
            stage.run (64);
            CHECK (ramp (stage).start == Approx (last).margin (1.0e-5));
            largest = std::max (largest, std::abs (ramp (stage).end - ramp (stage).start));
            last = ramp (stage).end;
        }
    };

    follow (100);
    CHECK (last == Approx (1));
    stage.send (ReleaseParam { fader, 0.1f });
    follow (100);
    CHECK (last == Approx (0.5));
    CHECK (largest < 0.5 * 64 / (0.09 * rate));
}

TEST_CASE ("A hand takes the tempo of the set, and the plan gets it back in time", "[engine][plan]")
{
    const auto plan = planOf ({ { .deck = 0, .asset = clicksAt (0, rate / 2, 4000000), .endBeat = 160, .id = 1 },
                                { .deck = 1, .asset = clicksAt (0, 60 * rate / 125, 4000000), .trackBpm = 125, .endBeat = 160, .id = 2 } });
    Stage stage;
    stage.player.publish (plan);
    stage.run (64 * 1000);
    stage.send (SetTempo { 126, 0.5f });
    stage.run (64 * 4000);

    Snapshot s;
    stage.player.describe (s);
    CHECK (s.tempoIsTaken);
    CHECK (s.bpm == Approx (126).margin (0.001));
    CHECK (stage.state (0).rate == Approx (1.05).margin (0.0001));
    stage.send (ReleaseTempo {});
    stage.run (64 * 4000);
    stage.player.describe (s);
    CHECK_FALSE (s.tempoIsTaken);
    CHECK (s.bpm == Approx (120).margin (0.001));
    CHECK (s.frame % 64 == 0);

    const auto a = clicksIn (stage.left (0), 100), b = clicksIn (stage.left (1), 100);
    REQUIRE (a.size() == b.size());
    for (std::size_t i = 0; i < a.size(); ++i) CHECK (std::abs (a[i] - b[i]) < 0.7);
}

TEST_CASE ("Without a plan the set has a tempo that hands can set", "[engine][plan]")
{
    Stage stage;
    stage.send (SetTempo { 130, 0 });
    stage.run (640);
    stage.player.load (0, { clicksAt (0, rate / 2, 900000), BeatGrid::steady (0, 120), 1, 1 });
    stage.send (SetSync { 0, true, true, 1 });
    stage.send (Jump { 0, 4.3, 0, 0 });
    stage.run (64);
    stage.send (Play { 0 });
    stage.run (64);
    // The cue sounds where it is, since there is nothing to be in phase with.
    CHECK (stage.state (0).beat == Approx (4.3).margin (0.01));
    stage.run (64 * 3000);
    CHECK (stage.state (0).rate == Approx (130.0 / 120));
}

TEST_CASE ("Seams between tracks and restarts leave no clicks", "[engine][plan]")
{
    for (const auto pitch : { Pitch::vinyl, Pitch::keyLocked })
    {
        Stage stage;
        stage.player.publish (planOf ({ { .asset = sineAt (300, 0.5, 900000), .startBeat = 1, .endBeat = 5, .pitch = pitch, .id = 1 },
                                        { .asset = sineAt (410, 0.5, 900000), .startBeat = 5, .endBeat = 9, .pitch = pitch, .id = 2 } }, { { 0, 123, false } }));
        stage.run (64 * 3500);
        CHECK (loudestClick (stage.left (0), 100, stage.left (0).size()).level < -55);
        CHECK (stage.count (Event::Kind::segmentStarted) == 2);
    }
}

namespace
{
/** Only so much of it is in memory. */
class PartlyThere final : public PcmAsset
{
public:
    PartlyThere (AssetRef a, Frame n) : whole (std::move (a)), there (n) {}
    Frame frames() const override                       { return whole->frames(); }
    int stems() const override                          { return whole->stems(); }

    bool read (int stem, Frame start, std::span<float> l, std::span<float> r) const noexcept override
    {
        if (start + (Frame) l.size() <= there) return whole->read (stem, start, l, r);
        std::fill (l.begin(), l.end(), 0.0f);
        std::fill (r.begin(), r.end(), 0.0f);
        return false;
    }

private:
    AssetRef whole;
    Frame there;
};
}

TEST_CASE ("Sound that isn't in memory yet fades out and is reported once", "[engine][plan]")
{
    Stage stage;
    stage.player.publish (planOf ({ { .asset = std::make_shared<PartlyThere> (sineAt (300, 0.5, 900000), 100000) } }));
    stage.run (64 * 3000);
    CHECK (stage.count (Event::Kind::starved) == 1);
    CHECK (stage.state (0).isStarved);
    CHECK (levelOf (stage.left (0), 102000, stage.left (0).size()) < -100);
    CHECK (loudestClick (stage.left (0), 200, stage.left (0).size()).level < -60);
}

TEST_CASE ("Sound that was replaced stays so, for what plays, what comes, and the next plan", "[engine][plan]")
{
    const auto old = sineAt (300, 0.5, 2000000), better = sineAt (300, 0.25, 2000000);
    const auto plan = planOf ({ { .deck = 0, .asset = old, .endBeat = 6, .pitch = Pitch::keyLocked, .id = 5 }, { .deck = 1, .asset = old, .startBeat = 6, .endBeat = 40, .id = 5 } });
    Stage stage;
    stage.player.publish (plan);
    stage.run (64 * 1000);
    stage.player.replaceAsset (5, better);
    stage.run (64 * 1500);

    const auto levelAt = [&] (int deck, std::size_t quantumIndex) { return levelOf (stage.left (deck), quantumIndex * 64, quantumIndex * 64 + 6400); };
    CHECK (levelAt (0, 800) == Approx (-9.03).margin (0.2));
    CHECK (levelAt (0, 1200) == Approx (-15.05).margin (0.2));
    CHECK (levelAt (1, 2300) == Approx (-15.05).margin (0.2));

    // The compiler may not have heard of it yet.
    stage.player.publish (revised (*plan, 2, stage.player.position() + stage.player.guard()));
    stage.run (64 * 1000);
    CHECK (levelAt (1, 3300) == Approx (-15.05).margin (0.2));
    CHECK (loudestClick (stage.left (0), 200, 64 * 2000).level < -60);
}
