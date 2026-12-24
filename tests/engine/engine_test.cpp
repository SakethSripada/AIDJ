#include "Allocations.h"
#include "ClickDetector.h"
#include "EngineTests.h"
#include "engine/Renderer.h"
#include <atomic>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstdio>
#include <ctime>
#include <thread>

using namespace aidj;
using namespace aidj::engine;
using namespace aidj::engine::test;
using Catch::Approx;

namespace
{
/** The engine as a device would run it, with what came out of the master. */
struct Device
{
    explicit Device (Config c = {}) : engine (c)
    {
        out.master = { block.channels[0].data(), block.channels[1].data() };
    }

    void run (int quanta)
    {
        for (int i = 0; i < quanta; ++i)
        {
            engine.render (out);
            heard.insert (heard.end(), block.channels[0].begin(), block.channels[0].end());
        }
        engine.publishSnapshot (1, 0.1f);
    }

    Engine engine;
    StereoBlock block;
    Output out;
    std::vector<float> heard;
};

std::shared_ptr<CompiledPlan> twoTracks (Pitch pitch = Pitch::keyLocked, int stems = 1)
{
    auto plan = planOf ({ { .deck = 0, .asset = musicAt (124, 1500000, stems), .trackBpm = 124, .startBeat = 2, .endBeat = 32, .pitch = pitch, .id = 1 },
                          { .deck = 1, .asset = musicAt (127, 1500000, stems), .trackBpm = 127, .startBeat = 16, .endBeat = 60, .pitch = pitch, .id = 2 } }, { { 0, 125, false } });
    const auto at = [&] (double beat) { return (Frame) plan->tempo.frameAt (beat); };
    plan->lanes.push_back ({ deckParam (0, DeckParam::fader), { { at (16), 1, LanePoint::Curve::equalPowerOut }, { at (32), 0 } } });
    plan->lanes.push_back ({ deckParam (1, DeckParam::fader), { { at (16), 0, LanePoint::Curve::equalPowerIn }, { at (32), 1 } } });
    return plan;
}
}

TEST_CASE ("The engine plays a plan through the mixer and shows what it does", "[engine]")
{
    Device device;
    device.engine.publish (twoTracks());
    device.run (6000);

    const auto s = device.engine.snapshot();
    CHECK (s.frame == 6000 * 64);
    CHECK (s.bpm == Approx (125));
    CHECK (s.beat == Approx (6000 * 64 / rate * 125 / 60));
    CHECK (s.decks[0].isPlaying);
    CHECK (s.decks[1].isPlaying);
    CHECK (s.decks[1].track == 2);
    CHECK (s.masterPeak[0] > 0.1f);
    CHECK (s.load == Approx (0.1f));
    CHECK (levelOf (device.heard, 200000, 380000) > -25);
}

TEST_CASE ("Pausing fades out, holds the clock, and goes on where it was", "[engine]")
{
    Device device;
    device.engine.publish (twoTracks());
    device.run (3000);
    device.engine.send ({ Pause { true } });
    device.run (100);
    const auto held = device.engine.position();
    device.run (500);
    CHECK (device.engine.position() == held);
    CHECK (device.engine.snapshot().isPaused);
    CHECK (held - 3000 * 64 <= (Frame) (0.02 * rate) + 128);
    CHECK (levelOf (device.heard, device.heard.size() - 6400, device.heard.size()) < -190);

    // Commands still arrive while it is held.
    const auto fader = deckParam (0, DeckParam::fader);
    device.engine.send ({ SetParam { fader, 0.3f, 0 }, asSoonAsPossible, 5 });
    device.engine.send ({ Pause { false } });
    device.run (500);
    CHECK (device.engine.snapshot().value (fader) == Approx (0.3));
    CHECK (device.engine.snapshot().isHeld (fader));
    CHECK (levelOf (device.heard, device.heard.size() - 6400, device.heard.size()) > -30);
}

TEST_CASE ("A render is the same every time, and in part the same as in whole", "[engine][render]")
{
    RenderRequest request;
    request.plan = twoTracks (Pitch::vinyl);
    request.from = 0;
    request.to = 600000;
    request.withDecks = true;
    const auto whole = render (request), again = render (request);
    REQUIRE (whole.master[0].size() == 600000);
    CHECK ((whole.master == again.master));
    CHECK_FALSE (whole.decks[0][0].empty());
    CHECK (whole.decks[2][0].empty());

    request.from = 300000;
    request.to = 400000;
    request.preRollSeconds = -1;
    const auto part = render (request);
    REQUIRE (part.master[0].size() == 100000);
    CHECK (std::equal (part.master[0].begin(), part.master[0].end(), whole.master[0].begin() + 300000));
}

TEST_CASE ("Rendered sound is where the plan has it, latency and all", "[engine][render]")
{
    RenderRequest request;
    request.plan = planOf ({ { .asset = clicksAt (0, rate / 2, 900000) } });
    request.from = 11025;
    request.to = 400000;
    const auto result = render (request);
    const auto clicks = clicksIn (result.master[0]);
    REQUIRE (clicks.size() > 10);

    // The filters of the isolator turn the phase of a pulse, by the same for each.
    double earliest = 100, latest = -100;
    for (const double at : clicks)
    {
        const double beat = (at + 11025) / (rate / 2);
        const double late = (beat - std::round (beat)) * rate / 2;
        earliest = std::min (earliest, late);
        latest = std::max (latest, late);
    }
    CHECK (earliest > -1);
    CHECK (latest < 10);
    CHECK (latest - earliest < 0.1);
}

TEST_CASE ("A render can be stopped, and takes commands at their frames", "[engine][render]")
{
    RenderRequest request;
    request.plan = twoTracks (Pitch::vinyl);
    request.to = 500000;
    int calls = 0;
    CHECK (render (request, [&] (double) { return ++calls < 3; }).wasCanceled);
    CHECK (calls == 3);

    for (int i = 0; i < 3000; ++i) request.commands.push_back ({ SetParam { masterParam (MasterParam::gain), i % 2 == 0 ? 0.5f : 1.0f, 0 }, i * 150, (std::uint32_t) i });
    const auto result = render (request);
    int applied = 0;
    for (const auto& e : result.events)
    {
        if (e.kind != Event::Kind::commandApplied) continue;
        ++applied;
        CHECK (e.at - (Frame) e.a * 150 >= 0);
        CHECK (e.at - (Frame) e.a * 150 < 64);
    }
    CHECK (applied == 3000);
}

TEST_CASE ("Hits of a plan sound on their frame", "[engine][render]")
{
    auto plan = planOf ({});
    plan->hits.push_back ({ .at = 100037, .length = 20000, .asset = clicksAt (500, 1.0e9, 30000) });
    RenderRequest request;
    request.plan = plan;
    request.to = 150000;
    const auto clicks = clicksIn (render (request).master[0]);
    REQUIRE (clicks.size() == 1);
    CHECK (std::abs (clicks[0] - 100537) < 1.5);
}

TEST_CASE ("The whole engine renders without allocating, whatever is asked of it", "[engine]")
{
    Device device;
    device.engine.publish (twoTracks (Pitch::keyLocked, 4));
    device.engine.loadSample (2, sineAt (800, 0.2, 40000), 1);
    device.engine.send ({ PlaySample { 2, 1, true, true } });
    device.engine.send ({ SetTempo { 128, 1 } });

    const auto allocations = aidj::test::allocationsIn ([&]
    {
        for (int i = 0; i < 3000; ++i)
        {
            device.engine.render (device.out);
            if (i % 4 == 0) device.engine.publishSnapshot (0, 0);
            if (i == 1000) device.engine.send ({ StopSample { 2 } });
            if (i == 1500) device.engine.send ({ TakeDeck { 1 } });
            if (i == 1600) device.engine.send ({ SetLoop { 1, 4, 4, true } });
        }
    });
    CHECK (allocations == 0);
}

TEST_CASE ("Snapshots are whole while the engine runs on another thread, and plans keep coming", "[engine]")
{
    Device device;
    const auto plan = twoTracks (Pitch::vinyl);
    device.engine.publish (plan);
    std::atomic<bool> isDone { false };

    std::thread audio ([&]
    {
        for (int i = 0; i < 20000; ++i)
        {
            device.engine.render (device.out);
            device.engine.publishSnapshot ((std::uint64_t) device.engine.position() * 3, 0);
        }
        isDone = true;
    });

    int torn = 0;
    std::uint64_t revision = 1;

    while (! isDone)
    {
        const auto s = device.engine.snapshot();
        torn += s.hostTimeNs != (std::uint64_t) s.frame * 3 ? 1 : 0;
        auto next = std::make_shared<CompiledPlan> (*plan);
        next->revision = ++revision;
        next->validFrom = s.frame + 50000;
        device.engine.publish (std::move (next));
        for (Event e; device.engine.nextEvent (e);) {}
    }

    audio.join();
    device.engine.collect();
    CHECK (torn == 0);
    CHECK (revision > 10);
}

TEST_CASE ("What four stretched decks of stems cost", "[engine][.performance]")
{
    Device device;
    std::vector<PlannedTrack> tracks;
    for (int d = 0; d < 4; ++d)
        tracks.push_back ({ .deck = d, .asset = musicAt (124 + d, 1500000, 4), .trackBpm = 124.0 + d, .endBeat = 60, .pitch = Pitch::keyLocked, .id = (std::uint64_t) d + 1 });
    device.engine.publish (planOf (std::move (tracks), { { 0, 126, false } }));

    // Time of the processor, not of the clock, since other programs run too.
    std::vector<double> blocks (1500);
    constexpr int quantaPerBlock = 8;
    for (auto& block : blocks)
    {
        const auto start = std::clock();
        for (int q = 0; q < quantaPerBlock; ++q) device.engine.render (device.out);
        block = 100.0 * (double) (std::clock() - start) / CLOCKS_PER_SEC * rate / (quantaPerBlock * quantum);
    }

    std::sort (blocks.begin(), blocks.end());
    std::printf ("median %.1f %%, 99th percentile %.1f %% of a block of 512\n", blocks[blocks.size() / 2], blocks[blocks.size() * 99 / 100]);
}
