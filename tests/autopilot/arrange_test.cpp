#include "Party.h"
#include "autopilot/Heard.h"
#include "autopilot/Order.h"
#include <algorithm>
#include <chrono>
#include <map>
#include <numeric>
#include <random>
#include <set>

using namespace spritz;
using namespace spritz::autopilot;
using namespace spritz::autopilot::test;

TEST_CASE ("The order found is close to the best one there is", "[autopilot]")
{
    std::mt19937 random (5);
    for (int trial = 0; trial < 5; ++trial)
    {
        OrderProblem p;
        p.count = 8;
        for (int i = 0; i < 64; ++i) { p.steps.push_back ((float) (random() % 1000) / 200); p.places.push_back ((float) (random() % 1000) / 500); }

        std::vector<int> order (8);
        std::iota (order.begin(), order.end(), 0);
        double best = 1000;
        do best = std::min (best, p.costOf (order)); while (std::next_permutation (order.begin(), order.end()));
        CHECK (p.costOf (findOrder (p, 1)) <= best * 1.02 + 0.001);
    }
}

TEST_CASE ("Two versions of a song are not played after each other", "[autopilot]")
{
    auto tracks = collection (20, 4);
    auto version = tracks[3];
    version.title += " (Instrumental)";
    auto untagged = tracks[7];
    untagged.title += "-instrumental";
    tracks.push_back (version);
    tracks.push_back (untagged);

    Party party (tracks);
    auto made = party.autopilot->arrange (party.ids, {});
    REQUIRE (made);
    party.plan = *made;
    std::map<std::string, std::size_t> places;
    for (std::size_t i = 0; i < party.plan.items.size(); ++i)
        if (const auto [before, isNew] = places.emplace (plan::songOf (party.at (i)), i); ! isNew) CHECK (i - before->second >= 4);
    CHECK (places.size() == 20);
}

TEST_CASE ("Arranging makes a set of all tracks that goes somewhere", "[autopilot]")
{
    Party party (collection (60, 21));
    const auto start = std::chrono::steady_clock::now();
    auto made = party.autopilot->arrange (party.ids, {});
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    REQUIRE (made);
    CHECK (seconds < 10);
    party.plan = *made;
    (void) party.timeline();

    std::set<TrackId> used;
    std::vector<double> energies;
    int farApart = 0, sameArtist = 0;
    for (std::size_t i = 0; i < party.plan.items.size(); ++i)
    {
        used.insert (party.plan.items[i].track);
        energies.push_back (party.at (i).analysis->energy);
        if (i == 0) continue;
        sameArtist += party.at (i).artist == party.at (i - 1).artist;
        farApart += library::fitBetween (party.at (i - 1), party.at (i)).score < 50;
    }
    CHECK (used.size() == 60);
    CHECK (party.plan.items.size() == 60);
    CHECK (sameArtist == 0);
    CHECK (farApart <= 6);

    // Quiet at first, strongest around three quarters, and a little less at the end.
    const auto level = [&] (std::size_t from, std::size_t to) { return std::accumulate (energies.begin() + (std::ptrdiff_t) from, energies.begin() + (std::ptrdiff_t) to, 0.0) / (double) (to - from); };
    CHECK (level (0, 12) < level (36, 51) - 2);
    CHECK (level (54, 60) < level (39, 51));
}

TEST_CASE ("An arrangement follows the energy that is asked for, and requests come early", "[autopilot]")
{
    Party party (collection (40, 22));
    Wish wish;
    wish.energy = { 9, 3 };
    wish.requested = { party.ids[5], party.ids[17] };
    const auto made = party.autopilot->arrange (party.ids, wish);
    REQUIRE (made);
    party.plan = *made;

    double first = 0, last = 0;
    for (std::size_t i = 0; i < 10; ++i) { first += party.at (i).analysis->energy / 10; last += party.at (30 + i).analysis->energy / 10; }
    CHECK (first > last + 2.5);

    std::size_t sum = 0;
    for (std::size_t i = 0; i < 40; ++i) if (std::count (wish.requested.begin(), wish.requested.end(), party.plan.items[i].track) > 0) sum += i;
    CHECK (sum < 39);
}

TEST_CASE ("Arranging copes with little, with bad input and with being stopped", "[autopilot]")
{
    auto tracks = collection (12, 23);
    tracks[3].analysis = nullptr;
    Party party (tracks);

    const auto one = party.autopilot->arrange ({ party.ids[0], party.ids[0], party.ids[3], 999999 }, {});
    REQUIRE (one);
    CHECK (one->items.size() == 1);
    CHECK_FALSE (party.autopilot->arrange ({}, {}));
    CHECK_FALSE (party.autopilot->arrange ({ party.ids[3] }, {}));
    CHECK_FALSE (party.autopilot->arrange (party.ids, {}, [] (double done) { return done < 0.3; }));

    double last = 0;
    bool isRising = true;
    REQUIRE (party.autopilot->arrange (party.ids, {}, [&] (double done) { isRising = isRising && done >= last && done <= 1; last = done; return true; }));
    CHECK (isRising);
}
