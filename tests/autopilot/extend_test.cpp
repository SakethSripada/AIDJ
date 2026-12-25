#include "Party.h"

using namespace spritz;
using namespace spritz::autopilot;
using namespace spritz::autopilot::test;

namespace
{
double beatsOf (const Party& party)     { return party.timeline().endBeat; }

bool sings (const Track& t, const plan::Loop& l)
{
    for (auto& v : t.analysis->vocals) if (v.start < (l.bar + l.bars) * 4 && v.end > l.bar * 4) return true;
    return false;
}
}

TEST_CASE ("Extending wins the bars that were asked for", "[autopilot]")
{
    Party party ({ invent ({ "Someone", "Sung", 124, "Am", 6, 128, { { 32 * 4, 40 * 4 }, { 56 * 4, 60 * 4 }, { 112 * 4, 120 * 4 } } }) });
    party.playOn();
    party.plan.items[0].outBar = 0;
    const double before = beatsOf (party);

    for (const double bars : { 1.0, 8.0, 30.0, 64.0, 200.0 })
        for (const double from : { 0.0, 33.0, 80.5, 119.0, 127.0, 127.9 })
        {
            auto& item = party.plan.items[0];
            item.loops.clear();
            REQUIRE (Autopilot::extend (party.plan, *party.library, from, bars));
            INFO (bars << " bars from " << from);
            CHECK (beatsOf (party) >= before + bars * 4 - 0.01);
            CHECK (beatsOf (party) <= before + bars * 4 + 8 * 4 * (double) item.loops.size());
            for (auto& l : item.loops)
            {
                CHECK (l.bar + l.bars > from);
                CHECK_FALSE (sings (party.at (0), l));
                if (from < 100) CHECK (l.bar >= from);
            }
        }
}

TEST_CASE ("Extending again and again keeps the music going", "[autopilot]")
{
    Party party ({ invent ({ "Someone", "Something" }) });
    party.playOn();
    party.plan.items[0].outBar = 0;

    double end = beatsOf (party);
    for (int i = 0; i < 40; ++i)
    {
        REQUIRE (Autopilot::extend (party.plan, *party.library, 120, 32));
        const double now = beatsOf (party);
        CHECK (now >= end + 32 * 4 - 0.01);
        end = now;
    }

    // And from there it still finds a way out.
    party.playOn ({}, 120);
    (void) party.timeline();
}

TEST_CASE ("What the autopilot meant to leave early plays on before anything is looped", "[autopilot]")
{
    Party party ({ invent ({ "Someone", "Something", 124, "Am", 6, 200 }) });
    party.playOn();
    auto& item = party.plan.items[0];
    const double before = item.outBar;
    REQUIRE (before > 0);
    REQUIRE (before < 150);

    REQUIRE (Autopilot::extend (party.plan, *party.library, before - 4, 20));
    CHECK (item.loops.empty());
    CHECK (item.outBar >= before + 20);

    const double end = beatsOf (party);
    REQUIRE (Autopilot::extend (party.plan, *party.library, before + 4, 200));
    CHECK (item.outBar == 200);
    CHECK_FALSE (item.loops.empty());
    CHECK (beatsOf (party) >= end + 200 * 4 - 0.01);
}

TEST_CASE ("A track in the middle of the plan stays longer, and the mix out of it stays as it is", "[autopilot]")
{
    Party party (collection (20, 3));
    for (int i = 0; i < 4; ++i) party.playOn();
    const auto mixes = party.plan.mixes;
    const auto before = party.timeline();

    REQUIRE (Autopilot::extend (party.plan, *party.library, 0, 16, party.plan.items[1].id));
    const auto after = party.timeline();
    CHECK (party.plan.mixes == mixes);
    CHECK (after.mixes[0].startBeat == before.mixes[0].startBeat);
    CHECK (after.mixes[1].startBeat >= before.mixes[1].startBeat + 16 * 4 - 0.01);
}

TEST_CASE ("Extending works without a grid, without analysis and on songs that never stop singing", "[autopilot]")
{
    auto beatless = invent ({ "A", "No beats" });
    auto analysis = std::make_shared<TrackAnalysis> (*beatless.analysis);
    analysis->grid = {};
    analysis->sections.clear();
    analysis->phrases.clear();
    beatless.analysis = analysis;

    auto unknown = invent ({ "B", "Never analyzed" });
    unknown.analysis = nullptr;
    auto sung = invent ({ "C", "All sung", 120, "Am", 5, 96, { { 0, 96 * 4 } } });

    Party party ({ beatless, unknown, sung });
    for (const auto id : party.ids)
    {
        plan::SetPlan plan;
        plan.items.resize (1);
        plan.items[0].id = 1;
        plan.items[0].track = id;
        REQUIRE (Autopilot::extend (plan, *party.library, 20, 16));
        REQUIRE_FALSE (plan.items[0].loops.empty());
        double won = 0;
        for (auto& l : plan.items[0].loops) { won += l.bars * (l.times - 1); CHECK (l.bar >= 20); }
        CHECK (won >= 16);
    }

    plan::SetPlan empty;
    CHECK_FALSE (Autopilot::extend (empty, *party.library, 0, 8));
}
