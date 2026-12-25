#pragma once

#include "plan/Compile.h"
#include "plan/Styles.h"
#include <map>
#include <string>

/** Tracks that nobody has recorded, with a known answer for everything. */
namespace spritz::plan::test
{
struct Sketch
{
    TrackId id = 1;
    double bpm = 120;
    int bars = 128;
    bool hasStems = true;
    std::string key = "Am";
    std::vector<BeatSpan> vocals {};
    double firstDownbeat = 0.25;
    float loudness = -14;
};

/** Intro of 16 bars, drop, breakdown, drop, outro of 16 bars; a phrase every 8. */
TrackRef invent (const Sketch&);

class Shelf : public TrackSource
{
public:
    Shelf (std::initializer_list<Sketch>);
    TrackRef find (TrackId) const override;
    void add (const Sketch&);

private:
    std::map<TrackId, TrackRef> tracks;
};

/** As long as asked and silent. */
AssetRef silence (Frame frames, int stems = numStems);

/** Two items and a mix between them, with the lanes of a style. */
SetPlan pairOf (std::string style, double atBar, double bars, double switchBar, const TrackSource&, double inBar = 0);

CompileOptions withSound();
CompileOptions editedAt (const Compiled& playing, Frame validFrom);

/** Fails the test with the message if it didn't work. */
Compiled compiled (const SetPlan&, const TrackSource&, const CompileOptions& = withSound());

std::string all (const std::vector<std::string>& notices);

const engine::Lane* laneOn (const engine::CompiledPlan&, int deck, std::string_view name);
double valueOn (const Compiled&, int deck, std::string_view name, Frame);

/** Beat of its track that a deck plays, taken from the segments, or nothing if it is silent there. */
std::optional<double> beatOn (const Compiled&, int deck, const TrackSource&, double setBeat);
}
