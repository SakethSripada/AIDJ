#include "Party.h"
#include "autopilot/Pairing.h"
#include <algorithm>
#include <catch2/generators/catch_generators.hpp>
#include <chrono>
#include <map>
#include <numeric>
#include <set>

using namespace spritz;
using namespace spritz::autopilot;
using namespace spritz::autopilot::test;

namespace
{
double mean (const std::vector<double>& v)      { return std::accumulate (v.begin(), v.end(), 0.0) / (double) v.size(); }

/** The fewest tracks between two plays of the same one, or a lot if none is repeated. */
std::size_t shortestReturn (const plan::SetPlan& plan)
{
    std::size_t shortest = 100000;
    for (std::size_t i = 0; i < plan.items.size(); ++i)
        for (std::size_t j = i + 1; j < plan.items.size(); ++j)
            if (plan.items[i].track == plan.items[j].track) shortest = std::min (shortest, j - i);
    return shortest;
}
}

TEST_CASE ("Four hours from 500 tracks", "[autopilot]")
{
    Party party (collection (500, 7), GENERATE (0, 1) == 0 ? critic::suggest : Party::nothingToSuggest);
    party.playFor (4);

    CHECK (shortestReturn (party.plan) == 100000);
    const auto minutes = stays (party.timeline());
    CHECK (mean (minutes) > 2);
    CHECK (mean (minutes) < 4);
    CHECK (*std::min_element (minutes.begin(), minutes.end()) > 1.2);
    CHECK (*std::max_element (minutes.begin(), minutes.end()) < 4.6);

    int farSteps = 0;
    std::vector<double> energies;
    for (std::size_t i = 0; i < party.plan.items.size(); ++i)
    {
        energies.push_back (party.at (i).analysis->energy);
        if (i == 0) continue;
        CHECK (party.at (i).artist != party.at (i - 1).artist);
        const auto fit = library::weigh (sideAs (party.at (i - 1)), sideAs (party.at (i)));
        if (std::abs (fit.stretch) > 0.05 || fit.key < 0.85f) ++farSteps;
    }
    CHECK (farSteps <= (int) party.plan.items.size() / 20);

    // Waves: the energy goes up for a while and comes down again, but the last hour is about as strong as the first.
    const double level = mean (energies);
    int rests = 0;
    for (std::size_t i = 1; i < energies.size(); ++i) rests += energies[i] < level - 0.6 && energies[i - 1] >= level - 0.6;
    CHECK (rests >= (int) energies.size() / 12);
    const auto quarter = (std::ptrdiff_t) energies.size() / 4;
    CHECK (std::abs (mean ({ energies.begin(), energies.begin() + quarter }) - mean ({ energies.end() - quarter, energies.end() })) < 1.5);
}

TEST_CASE ("The styles vary", "[autopilot]")
{
    Party party (collection (200, 3), GENERATE (0, 1) == 0 ? critic::suggest : Party::nothingToSuggest);
    party.playFor (2);

    std::map<std::string, int> uses;
    for (auto& m : party.plan.mixes) ++uses[m.style];
    CHECK (uses.size() >= 3);
    for (std::size_t i = 3; i < party.plan.mixes.size(); ++i)
    {
        const auto& m = party.plan.mixes;
        CHECK_FALSE ((m[i].style == m[i - 1].style && m[i].style == m[i - 2].style && m[i].style == m[i - 3].style));
    }
}

TEST_CASE ("Six tracks in keys that clash last for hours", "[autopilot]")
{
    std::vector<Track> tracks;
    for (const auto* key : { "Am", "A#m", "Bm", "Cm", "C#m", "Dm" })
        tracks.push_back (invent ({ std::string ("Artist ") + key, std::string ("Song in ") + key, 124, key, 6 }));

    Party party (tracks, GENERATE (0, 1) == 0 ? critic::suggest : Party::nothingToSuggest);
    party.playFor (2);
    CHECK (shortestReturn (party.plan) >= 4);
}

TEST_CASE ("Tempos from 80 to 175", "[autopilot]")
{
    Party party (collection (120, 11, 80, 175), GENERATE (0, 1) == 0 ? critic::suggest : Party::nothingToSuggest);
    party.playFor (4);
    CHECK (shortestReturn (party.plan) >= 72);
    const auto minutes = stays (party.timeline());
    CHECK (*std::min_element (minutes.begin(), minutes.end()) > 0.9);

    // Whatever sounds together is close in tempo; the big steps are left to styles that don't blend.
    for (auto& mix : party.plan.mixes)
    {
        const auto &a = *party.plan.item (mix.from), &b = *party.plan.item (mix.to);
        const double from = party.library->find (a.track)->analysis->grid.bpm() * a.tempoRatio, to = party.library->find (b.track)->analysis->grid.bpm() * b.tempoRatio;
        if (mix.bars >= 8) CHECK (std::abs (to / from - 1) < 0.085);
    }
}

TEST_CASE ("Half and double tempo are mixed on the beat", "[autopilot]")
{
    std::vector<Track> tracks;
    for (int i = 0; i < 24; ++i)
        tracks.push_back (invent ({ "Artist " + std::to_string (i), "Song " + std::to_string (i), i % 2 == 0 ? 87.0 : 174.0, "Am", 6, i % 2 == 0 ? 96 : 176 }));
    Party party (tracks, GENERATE (0, 1) == 0 ? critic::suggest : Party::nothingToSuggest);
    party.playFor (0.8);

    const auto timeline = party.timeline();
    int folded = 0;
    for (std::size_t i = 0; i < party.plan.mixes.size(); ++i)
    {
        const auto& mix = party.plan.mixes[i];
        folded += party.plan.items[i + 1].tempoRatio != 1 || party.plan.items[i].tempoRatio != 1;
        INFO (mix.style << " from i" << mix.from << " x" << party.plan.items[i].tempoRatio << " to i" << mix.to << " x" << party.plan.items[i + 1].tempoRatio);

        // Both change over where one of their phrases starts.
        for (const int id : { mix.from, mix.to })
        {
            const auto* place = timeline.find (id);
            const double bar = place->trackBeatAt (timeline.findMix (mix.id)->switchBeat - (id == mix.from ? 0.001 : -0.001)) / 4;
            CHECK (std::abs (std::remainder (bar, 8)) < 0.01);
        }
    }
    CHECK (folded > 3);
}

TEST_CASE ("One track is enough", "[autopilot]")
{
    Party party ({ invent ({ "Someone", "The only one" }) }, GENERATE (0, 1) == 0 ? critic::suggest : Party::nothingToSuggest);
    party.playFor (1);
    CHECK (party.plan.items.size() > 10);
}

TEST_CASE ("Tracks without analysis are passed over", "[autopilot]")
{
    auto tracks = collection (20, 5);
    for (std::size_t i = 0; i < tracks.size(); i += 2) tracks[i].analysis = nullptr;
    auto beatless = std::make_shared<TrackAnalysis> (*tracks[1].analysis);
    beatless->grid = {};
    tracks[1].analysis = beatless;

    Party party (tracks);
    party.playFor (0.5);
    for (auto& i : party.plan.items) CHECK ((party.library->find (i.track)->analysis != nullptr && i.track != party.ids[1]));

    for (auto& t : tracks) t.analysis = nullptr;
    Party silent (tracks);
    const auto step = silent.autopilot->next ({}, {}, 0, 0);
    REQUIRE_FALSE (step);
    CHECK (step.error().message.find ("analyzed") != std::string::npos);
}

TEST_CASE ("The same question has the same answer, another seed another one", "[autopilot]")
{
    const auto tracks = collection (300, 9);
    Party one (tracks), two (tracks), other (tracks);
    Wish wish;
    wish.now = 1'800'000'000;
    one.playFor (0.5, wish);
    two.playFor (0.5, wish);
    CHECK (one.plan == two.plan);

    wish.seed = 2;
    other.playFor (0.5, wish);
    CHECK_FALSE (one.plan == other.plan);
}

TEST_CASE ("A mix can be found from any bar of the track", "[autopilot]")
{
    Party party (collection (30, 2), GENERATE (0, 1) == 0 ? critic::suggest : Party::nothingToSuggest);
    party.playOn();
    const auto before = party.plan;
    const double end = party.at (0).analysis->bars;

    for (double earliest = 0; earliest <= end; earliest += 0.75)
    {
        party.plan = before;
        const auto step = party.playOn ({}, earliest);
        INFO ("earliest bar " << earliest << " of " << end << ", " << step.mix.style);
        CHECK (step.mix.atBar >= earliest - 1e-6);
        (void) party.timeline();
    }

    party.plan = before;
    const auto late = party.autopilot->next (party.plan, {}, end + 1, 0);
    REQUIRE_FALSE (late);
    CHECK (late.error().message.find ("extend") != std::string::npos);
}

TEST_CASE ("A request that fits comes next, one that doesn't is led up to", "[autopilot]")
{
    std::vector<Track> tracks;
    for (int bpm = 100; bpm <= 150; bpm += 2)
        for (const auto* key : { "Am", "Em", "Bm", "Dm", "Gm", "F#m" })
            tracks.push_back (invent ({ "Artist " + std::to_string (tracks.size()), std::string (key) + " " + std::to_string (bpm), (double) bpm, key, 6 }));
    const auto idOf = [&] (Party& party, const std::string& title)
    {
        for (std::size_t i = 0; i < tracks.size(); ++i) if (tracks[i].title == title) return party.ids[i];
        return TrackId {};
    };

    Party party (tracks);
    plan::Item first;
    first.id = 1;
    first.track = idOf (party, "Am 110");
    party.plan.items = { first };
    party.plan.nextId = 2;

    SECTION ("near")
    {
        Wish wish;
        wish.requested = { idOf (party, "Em 112") };
        CHECK (party.playOn (wish).item.track == wish.requested[0]);
        CHECK (party.playOn (wish).item.track != wish.requested[0]);        // once is enough
    }

    SECTION ("far")
    {
        Wish wish;
        wish.requested = { idOf (party, "F#m 142") };
        std::size_t steps = 1;
        const auto bridge = party.playOn (wish);
        CHECK (bridge.item.track != wish.requested[0]);
        CHECK (bridge.why.find ("asked for") != std::string::npos);
        while (party.plan.items.back().track != wish.requested[0]) { party.playOn (wish); REQUIRE (++steps <= 4); }

        // No step on the way is as long as the whole way at once.
        const auto jump = [&] (std::size_t i) { return std::abs (std::log (party.at (i).analysis->grid.bpm() / party.at (i - 1).analysis->grid.bpm())); };
        for (std::size_t i = 1; i < party.plan.items.size(); ++i) CHECK (jump (i) < std::log (142.0 / 110) * 0.7);
    }

    SECTION ("with nothing in between")
    {
        Wish wish;
        wish.requested = { idOf (party, "F#m 142") };
        wish.pool = { first.track, idOf (party, "Am 110"), idOf (party, "Dm 100") };
        CHECK (party.playOn (wish).item.track == wish.requested[0]);
    }
}

TEST_CASE ("What was played tonight isn't played again, even if the plan has forgotten it", "[autopilot]")
{
    Party party (collection (60, 4));
    party.playFor (1);
    const auto played = party.plan;

    Wish wish;
    wish.now = 1'800'000'000;
    for (std::size_t i = 0; i + 1 < played.items.size(); ++i)
    {
        library::Played p;
        p.track = played.items[i].track;
        p.at = wish.now - 200 * (std::int64_t) (played.items.size() - i);
        party.library->notePlayed (p);
    }

    party.plan.items = { played.items.back() };
    party.plan.mixes.clear();
    party.playFor (1, wish);
    for (std::size_t i = 1; i < party.plan.items.size(); ++i)
        CHECK (std::none_of (played.items.begin(), played.items.end(), [&] (auto& p) { return p.track == party.plan.items[i].track; }));

    // A day later they may.
    wish.now += 24 * 3600;
    wish.pool = { played.items[0].track, played.items[1].track, played.items.back().track };
    party.plan.items = { played.items.back() };
    party.plan.mixes.clear();
    CHECK (party.playOn (wish).item.track != played.items.back().track);
}

TEST_CASE ("The energy goes where it is asked to, step by step", "[autopilot]")
{
    Party party (collection (300, 6));
    Wish wish;
    wish.energy = { 3.5f };
    for (int i = 0; i < 5; ++i) party.playOn (wish);
    CHECK (party.at (4).analysis->energy < 5);

    wish.energy = { 9 };
    for (int i = 0; i < 6; ++i) party.playOn (wish);
    CHECK (party.at (10).analysis->energy > 7.5f);
    for (std::size_t i = 6; i < 11; ++i) CHECK (party.at (i).analysis->energy - party.at (i - 1).analysis->energy < 4);
}

TEST_CASE ("Tracks stay as long as asked", "[autopilot]")
{
    Party party (collection (100, 8));
    Wish wish;
    wish.barsPerTrack = 48;
    party.playFor (0.7, wish);
    std::vector<double> bars;
    const auto timeline = party.timeline();
    for (std::size_t i = 1; i < timeline.mixes.size(); ++i) bars.push_back ((timeline.mixes[i].switchBeat - timeline.mixes[i - 1].switchBeat) / 4);
    CHECK (mean (bars) > 40);
    CHECK (mean (bars) < 58);
}

TEST_CASE ("The plan runs out in time for the next mix", "[autopilot]")
{
    // The way the session does it: it asks when less than 90 seconds are left, and thinks for half of them.
    std::vector<Track> tracks;
    for (int i = 0; i < 40; ++i) tracks.push_back (invent ({ "Artist " + std::to_string (i), "Long " + std::to_string (i), 122.0 + i % 5, "Am", 5 + (float) (i % 4), 240 }));
    Party party (tracks);
    party.playOn();

    for (int i = 0; i < 15; ++i)
    {
        const auto timeline = party.timeline();
        const auto now = timeline.end - 48 * 44100;
        party.playOn ({}, timeline.places.back().trackBeatAt (timeline.tempo.beatAt ((double) now)) / 4);
    }

    const auto minutes = stays (party.timeline());
    CHECK (mean (minutes) < 3.6);
    CHECK (*std::max_element (minutes.begin(), minutes.end()) < 4.6);
    for (std::size_t i = 0; i < party.plan.mixes.size(); ++i)
    {
        const auto& m = party.plan.mixes[i];
        const auto& phrases = party.at (i).analysis->phrases;
        const double change = m.atBar + m.switchBar;
        CHECK (std::any_of (phrases.begin(), phrases.end(), [&] (int p) { return std::abs (p - change) < 0.01; }));
    }
}

TEST_CASE ("Suggestions are checked before they are used", "[autopilot]")
{
    const auto suggest = [] (const critic::SuggestRequest& r, const critic::Sources&, const std::function<bool (double)>&) -> Result<std::vector<critic::Suggested>>
    {
        critic::Suggested broken, good;
        broken.score = 95;
        broken.mix.atBar = r.earliestBar;
        broken.mix.bars = 8;
        broken.mix.switchBar = 12;                  // after its end
        good.score = 80;
        good.mix.atBar = r.earliestBar;
        good.mix.style = "long blend";
        good.reason = "a good reason";
        return std::vector { broken, good };
    };

    Party party (collection (30, 1), suggest);
    party.playOn();
    const auto step = party.playOn();
    CHECK (step.mix.style == "long blend");
    CHECK (step.why.find ("a good reason") != std::string::npos);
    CHECK (step.item.isAutomatic);
    (void) party.timeline();
}

TEST_CASE ("With time to spend it listens, and stops when the time is over", "[autopilot]")
{
    int heard = 0;
    const auto suggest = [&heard] (const critic::SuggestRequest& r, const critic::Sources&, const std::function<bool (double)>& keepGoing) -> Result<std::vector<critic::Suggested>>
    {
        critic::Suggested s;
        s.mix.atBar = r.earliestBar;
        s.mix.style = r.renders > 0 ? "long blend" : "bass swap";
        s.score = 70;
        if (r.renders > 0)
        {
            ++heard;
            if (heard > 1) while (keepGoing (0)) {}         // the second one takes forever
        }
        return std::vector { s };
    };

    Party party (collection (30, 1), suggest);
    party.playOn();
    const auto start = std::chrono::steady_clock::now();
    const auto step = party.autopilot->next (party.plan, {}, 0, 0.2);
    CHECK (std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count() < 5);
    REQUIRE (step);
    CHECK (heard == 2);
    CHECK (step->mix.style == "long blend");
}

TEST_CASE ("Choosing from 10,000 tracks takes under 50 ms", "[autopilot]")
{
    Party party (collection (10000, 12), critic::suggest);
    for (int i = 0; i < 5; ++i) party.playOn();

    // The best of some, because other programs run on this machine too.
    double least = 1000;
    for (int i = 0; i < 10; ++i)
    {
        const auto start = std::chrono::steady_clock::now();
        REQUIRE (party.autopilot->next (party.plan, {}, 0, 0));
        least = std::min (least, std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count());
    }
    INFO (least << " ms");
    CHECK (least < 50);
    if (least >= 1) SUCCEED ("took " << least << " ms");
}
