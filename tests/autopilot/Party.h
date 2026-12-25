#pragma once

#include "autopilot/Autopilot.h"
#include "plan/Compile.h"
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <random>

/** A library of tracks that nobody has recorded, and an autopilot that plays them. */
namespace spritz::autopilot::test
{
struct Sketch
{
    std::string artist, title;
    double bpm = 124;
    std::string key = "Am";
    float energy = 5;
    int bars = 144;
    std::vector<BeatSpan> vocals {};
};

/** Intro of 16 bars, verse, build, drop, breakdown, drop, outro of 16; a phrase every 8. */
Track invent (const Sketch&);

class Party
{
public:
    explicit Party (const std::vector<Track>&, Autopilot::Suggester = nothingToSuggest);
    ~Party();
    Party (const Party&) = delete;
    Party& operator= (const Party&) = delete;

    /** What critic::suggest answers when nothing is acceptable. */
    static Result<std::vector<critic::Suggested>> nothingToSuggest (const critic::SuggestRequest&, const critic::Sources&, const std::function<bool (double)>&);

    /** Lets it play from where the plan ends for some hours. Fails if it stops, or if a plan doesn't compile. */
    void playFor (double hours, const Wish& = {});
    /** One more track. */
    Step playOn (const Wish& = {}, double earliestBar = 0);

    plan::Timeline timeline() const;
    const Track& at (std::size_t place) const;
    critic::Sources sources() const                 { return { *library, {}, {} }; }

    std::shared_ptr<library::Library> library;
    std::vector<TrackId> ids;                       // in the order they were given
    plan::SetPlan plan;
    std::unique_ptr<Autopilot> autopilot;

private:
    std::filesystem::path folder;
};

/** Minutes between the switches of neighboring mixes. */
std::vector<double> stays (const plan::Timeline&);

/** As many tracks as asked, of house and techno mostly, by about a quarter as many artists. */
std::vector<Track> collection (int count, std::uint32_t seed, double slowest = 118, double fastest = 132);
}
