#pragma once

#include "music/Track.h"
#include "plan/Compile.h"
#include "plan/compile/Route.h"
#include <string>

namespace spritz::plan
{
/** An item or a layer on its way from the document to a deck. Places are in beats of the set. */
struct Voice
{
    int id = 0;
    TrackRef track;
    const Item* item = nullptr;                 // one of the two
    const Layer* layer = nullptr;
    const Mix* in = nullptr;                    // the mix that brings it, and the one that takes it away
    const Mix* out = nullptr;

    Route route;
    double start = 0, end = 0;
    double outStart = 0;                        // where `out` begins, or the end
    int deck = -1;
    bool hasBegun = false;                      // before validFrom, so its place is fixed

    bool isLayer() const                        { return layer != nullptr; }
    double ratio() const                        { return isLayer() ? layer->tempoRatio : item->tempoRatio; }
    double inEnd() const                        { return in != nullptr ? start + in->bars * 4 : start; }
    double bpm() const                          { return track->analysis->grid.bpm() * ratio(); }
    const std::vector<Lane>& lanes() const      { return isLayer() ? layer->lanes : item->lanes; }
    std::string name() const                    { return (isLayer() ? "l" : "i") + std::to_string (id); }
};

/** The places of a mix, in beats of the set. */
struct MixSpan { const Mix* mix; const Voice *from, *to; double start, change, end; };

/** Everything that the later steps of compile() work from. */
struct Draft
{
    std::vector<Voice> voices;                  // the items in order, then the layers in order of their starts
    std::size_t items = 0;
    std::vector<MixSpan> mixes;
    std::vector<std::string> notices;

    std::span<const Voice> itemVoices() const   { return { voices.data(), items }; }
    const Voice* find (int id) const;
};

/** Where everything is in the set. Doesn't need the tempo yet, since the document counts in bars. */
Result<Draft> layOut (const SetPlan&, const TrackSource&, const CompileOptions&);

/** Gives everything a deck: what is playing keeps its own, items take turns, layers go on top. */
Status assignDecks (Draft&, const CompileOptions&);

Result<TempoMap> planTempo (const SetPlan&, const Draft&, const CompileOptions&);

/** The last beat of what `current` has fixed; less than any beat if there is nothing. */
double fenceBeat (const CompileOptions&);

const Lane* laneOf (const std::vector<Lane>&, std::string_view printedName);

std::vector<std::string> findNotices (const Draft&, const TempoMap&, const CompileOptions&);
}
