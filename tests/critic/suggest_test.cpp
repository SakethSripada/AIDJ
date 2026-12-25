#include "Band.h"
#include "critic/Suggest.h"
#include "plan/Styles.h"
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <set>

namespace spritz::critic::test
{
namespace
{
SuggestRequest from (const Band& band, const std::string& a, const std::string& b)
{
    SuggestRequest request;
    plan::Item item;
    item.id = 1;
    item.track = band.id (a);
    request.plan.items = { item };
    request.plan.nextId = 2;
    request.from = 1;
    request.to = band.id (b);
    request.renders = 0;
    return request;
}

std::vector<Suggested> suggestions (const SuggestRequest& request, const Band& band)
{
    auto found = suggest (request, band.sources());
    INFO ((found ? std::string() : found.error().message));
    REQUIRE (found);
    return *found;
}
}

TEST_CASE ("suggestions are complete, sorted and different from one another", "[critic][suggest]")
{
    const Band band ({ { .name = "a", .bpm = 125 }, { .name = "b", .bpm = 126, .root = 4 } });
    auto request = from (band, "a", "b");
    request.count = 5;
    const auto found = suggestions (request, band);
    REQUIRE (found.size() == 5);
    CHECK (band.asked == 0);

    std::set<std::string> seen;
    for (std::size_t i = 0; i < found.size(); ++i)
    {
        const auto& s = found[i];
        INFO (s.mix.style << " at " << s.mix.atBar << " in " << s.mix.inBar);
        CHECK (plan::findStyle (s.mix.style) != nullptr);
        CHECK_FALSE (s.reason.empty());
        CHECK (s.report.findings.empty());
        if (i > 0) CHECK (s.score <= found[i - 1].score);
        CHECK (seen.insert (s.mix.style + std::to_string (s.mix.atBar + s.mix.switchBar) + "/" + std::to_string (s.mix.inBar + s.mix.switchBar)).second);

        // Both change over where a phrase starts.
        CHECK ((int) (s.mix.atBar + s.mix.switchBar) % 8 == 0);
        CHECK ((int) (s.mix.inBar + s.mix.switchBar) % 8 == 0);
        if (s.mix.bars > 0) CHECK_FALSE (s.mix.outLanes.empty());
    }
}

TEST_CASE ("rules alone take no time", "[critic][suggest]")
{
    const Band band ({ { .name = "a", .bpm = 125 }, { .name = "b", .bpm = 126, .root = 4 } });
    const auto request = from (band, "a", "b");
    const auto start = std::chrono::steady_clock::now();
    CHECK_FALSE (suggestions (request, band).empty());
    CHECK (std::chrono::steady_clock::now() - start < std::chrono::milliseconds (200));      // 5 on an idle machine
}

TEST_CASE ("suggestions stay between the bars that are asked for", "[critic][suggest]")
{
    const Band band ({ { .name = "a", .bpm = 125 }, { .name = "b", .bpm = 126, .root = 4 } });
    auto request = from (band, "a", "b");
    request.count = 10;
    request.earliestBar = 20;
    request.latestBar = 34;
    for (const auto& s : suggestions (request, band))
    {
        CHECK (s.mix.atBar >= 20);
        CHECK (s.mix.atBar <= 34);
    }

    request.style = "echo";
    for (const auto& s : suggestions (request, band)) CHECK (s.mix.style == "echo out");
    request.style = "polka";
    CHECK_FALSE (suggest (request, band.sources()));
}

TEST_CASE ("tracks that don't fit are joined in ways that hide it", "[critic][suggest]")
{
    const Band band ({ { .name = "a", .bpm = 125 }, { .name = "fast", .bpm = 160 }, { .name = "double", .bpm = 63 }, { .name = "semitone", .bpm = 126, .root = 10 } });

    for (const auto& s : suggestions (from (band, "a", "fast"), band))
    {
        INFO (s.mix.style);
        CHECK (plan::findStyle (s.mix.style)->tempo != plan::TempoMove::blend);
    }
    for (const auto& s : suggestions (from (band, "a", "double"), band)) CHECK (s.tempoRatio == 2);

    // A semitone can be shifted away. Otherwise the notes must not meet.
    const auto apart = suggestions (from (band, "a", "semitone"), band);
    REQUIRE_FALSE (apart.empty());
}

TEST_CASE ("rendered suggestions have been listened to", "[critic][suggest]")
{
    const Band band ({ { .name = "a", .bpm = 125, .vocals = { { 150, 170 } } }, { .name = "b", .bpm = 126, .root = 4, .vocals = { { 40, 60 } } } });
    auto request = from (band, "a", "b");
    request.renders = 4;
    double last = 0;
    const auto found = suggest (request, band.sources(), [&] (double part) { last = part; return true; });
    REQUIRE (found);
    REQUIRE_FALSE (found->empty());
    CHECK (last == 1);
    CHECK (band.asked == 2);
    for (const auto& s : *found)
    {
        INFO (s.mix.style << ": " << s.reason);
        CHECK_FALSE (s.report.findings.empty());
        CHECK_FALSE (s.report.hasFault());
    }

    CHECK_FALSE (suggest (request, band.sources(), [] (double) { return false; }));
}
}
