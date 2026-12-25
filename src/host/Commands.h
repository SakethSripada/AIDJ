#pragma once

#include "host/Arguments.h"
#include "session/Session.h"
#include <iosfwd>

/** What the program spritz can do. Each writes its results to `out` and how far it is to `progress`. */
namespace spritz::host
{
struct Console { std::ostream& out; std::ostream& progress; };

/** Adds folders and files to the library, and analyzes what is new. */
Status importMusic (session::Session&, const std::vector<std::string>& paths, Console);
/** Tracks that match a search, all of them without one, with what is known about each. */
Status listTracks (session::Session&, const std::string& search, Console);

struct MixOptions
{
    std::string file;                           // .wav or .flac; empty only prints the plan
    std::vector<float> energy;                  // the way of the set, from 1 to 10
    double barsPerTrack = 0;
    bool stems = false;                         // separates the tracks first, for mixes that need it
};
/** Makes a set of a folder: chooses the order, joins the tracks and renders it. */
Status mixFolder (session::Session&, const std::vector<std::string>& paths, const MixOptions&, Console);

/** The plan with a clock beside it: when each track and each mix begins. */
void printPlan (const plan::SetPlan&, const plan::Timeline&, const TrackSource&, std::ostream&);
}
